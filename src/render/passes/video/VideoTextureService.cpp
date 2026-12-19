#include "src/render/gpu/core/PipelineCompileLock.hpp"
#include "src/render/passes/video/VideoTextureService.hpp"

#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/pipeline/VideoConvertPushConstants.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"

#include <backends/imgui_impl_vulkan.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#endif

namespace {

#ifdef HAVE_FFMPEG
using Clock = std::chrono::steady_clock;
double nowMs() {
    return std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count();
}
#endif

std::string lowerExtension(const std::string& path) {
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

#ifdef HAVE_FFMPEG
std::string envString(const char* name) {
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string();
}

bool envFlag(const char* name) {
    const std::string v = envString(name);
    return !v.empty() && v != "0";
}

int64_t fileBytes(const std::string& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    return ec ? 0 : static_cast<int64_t>(size);
}
#endif

}  // namespace

#ifdef HAVE_FFMPEG

namespace {

// rgb = matrix * (Y, U, V) + offset, derived from the stream's colour metadata
// so the compute shader stays codec-agnostic: BT.601/709/2020 with limited
// (MPEG) or full (JPEG) range; anything unknown falls back to BT.709 limited,
// which is what the converted assets use.
struct ColourConversion {
    float matrix[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    float offset[3] = {0, 0, 0};

    void build(AVColorSpace space, AVColorRange range) {
        float kr = 0.2126f, kb = 0.0722f;  // BT.709
        switch (space) {
            case AVCOL_SPC_BT470BG:
            case AVCOL_SPC_SMPTE170M:
            case AVCOL_SPC_SMPTE240M:
                kr = 0.299f; kb = 0.114f; break;      // BT.601
            case AVCOL_SPC_BT2020_NCL:
            case AVCOL_SPC_BT2020_CL:
                kr = 0.2627f; kb = 0.0593f; break;    // BT.2020
            default: break;                            // BT.709 / unspecified
        }
        const bool limited = (range != AVCOL_RANGE_JPEG);
        const float kg = 1.0f - kr - kb;
        const float yScale = limited ? 255.0f / 219.0f : 1.0f;
        const float cScale = limited ? 255.0f / 224.0f : 1.0f;
        const float yOff = limited ? 16.0f / 255.0f : 0.0f;
        const float cOff = 0.5f;

        matrix[0][0] = yScale;
        matrix[0][1] = 0.0f;
        matrix[0][2] = 2.0f * (1.0f - kr) * cScale;
        matrix[1][0] = yScale;
        matrix[1][1] = -(2.0f * kb * (1.0f - kb) / kg) * cScale;
        matrix[1][2] = -(2.0f * kr * (1.0f - kr) / kg) * cScale;
        matrix[2][0] = yScale;
        matrix[2][1] = 2.0f * (1.0f - kb) * cScale;
        matrix[2][2] = 0.0f;
        for (int r = 0; r < 3; ++r) {
            offset[r] = -matrix[r][0] * yOff - (matrix[r][1] + matrix[r][2]) * cOff;
        }
    }
};

constexpr int kSlots = 4;  // staging buffers per video: decoder thread <-> GPU

struct Video {
    // identity
    std::string path;
    uint64_t id = 0;     // stable identity for deferred upload callbacks (R10)
    uint32_t slot = 0;   // logical slot; physical layers are slot*kRing + ring

    // published state, guarded by `mutex`
    VideoTextureService::VideoState st;

    // ── upload ring (R8) ──────────────────────────────────────────────────
    // Each logical slot owns kRing physical array layers. The main thread
    // marks the layer an upload targets busy; the deferred fence callback
    // clears it and records the completion. `currentRing` is only published by
    // the main thread in updateVideo(), after the upload timeline wait for that
    // completion has been registered for the next frame submit, so no frame can
    // sample a layer whose write has no GPU-side dependency. `completedRing` /
    // `completedValue` are written by the fence callback under `mutex`;
    // `publishedValue` is main-thread only.
    bool ringBusy[VideoTextureService::kLayerRing] = {};
    uint32_t completedRing = 0;                     // guarded by mutex
    uint64_t completedValue = 0;                    // guarded by mutex
    uint64_t publishedValue = 0;                    // main thread
    std::atomic<uint32_t> currentRing{0};           // sampled physical ring layer
    std::array<VkDescriptorSet, VideoTextureService::kLayerRing> descSets{};

    // decoded geometry
    int width = 0, height = 0;
    int chromaWidth = 0, chromaHeight = 0;
    int64_t packedBytes = 0;
    int64_t startPts = 0;            // first stream timestamp (loop-cache window)
    double frameDuration = 1.0 / 30.0;
    VideoConvertPushConstants pc{};

    // decoder (worker thread only)
    AVFormatContext* fmt = nullptr;
    AVCodecContext* dec = nullptr;
    SwsContext* sws = nullptr;      // only for non 4:2:0 8-bit software formats
    int streamIndex = -1;
    AVRational timeBase{1, 1};
    bool hwDecode = false;
    bool eof = false;
    bool flushSent = false;
    int64_t fallbackPts = 0;        // used when the container omits timestamps
    AVFrame* frame = nullptr;
    AVFrame* swFrame = nullptr;
    AVPacket* pkt = nullptr;

    // Loop-frame cache (R9, worker thread only): packed bytes of a frame near
    // the start of a looping clip. On a loop wrap the worker publishes it
    // straight from here (non-blocking staging-slot acquisition) and then
    // seeks/decodes in the background, so the visible gap at the loop point no
    // longer waits for the keyframe seek.
    std::vector<uint8_t> loopCache;
    int64_t loopCachePts = INT64_MIN;
    bool loopCacheValid = false;

    // worker <-> main thread
    std::thread worker;
    std::mutex mutex;
    std::condition_variable requestCv;  // main -> worker
    std::condition_variable slotCv;     // main -> worker (staging slot freed)
    bool quit = false;
    bool started = false;
    bool hasRequest = false;
    uint64_t requestSeq = 0;
    uint64_t servedSeq = 0;
    int64_t requestPts = 0;
    bool forceSeek = false;
    int64_t lastSuppressedPts = INT64_MIN;  // diagnostics: last skipped target
    struct PublishedFrame {
        int slot = -1;
        int64_t pts = 0;
    };
    std::deque<PublishedFrame> publishedQueue;
    int64_t materializedPts = INT64_MIN;
    int uploadsInFlight = 0;
    int slotCursor = 0;
    bool slotInUse[kSlots] = {};
    std::atomic<bool> workerBusy{false};

    // Deterministic offline mode (main thread): saved state restored by
    // endDeterministicPlayback(), plus the last requested video timestamp so
    // unchanged target frames are not decoded/uploaded again.
    bool detSavedValid = false;
    double detSavedClock = 0.0;
    bool detSavedPlaying = true;
    bool detSavedLooping = true;
    float detSavedRate = 1.0f;
    int64_t detLastRequestedPts = INT64_MIN;

    // Unload/retire (main thread): `primePending` defers the black clear until
    // the clip's in-flight uploads retired, and `secondsSinceLoad` is the
    // uploads/s window carried in VideoState.
    bool primePending = false;
    double secondsSinceLoad = 0.0;

    // GPU
    Buffer slots[kSlots];
    VkImage yuvImage = VK_NULL_HANDLE;
    VmaAllocation yuvAlloc = VK_NULL_HANDLE;
    VkImageView yuvView = VK_NULL_HANDLE;
    VkImageLayout yuvLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint64_t yuvBytes = 0;
    uint64_t stagingBytes = 0;

    // instrumentation accumulators, guarded by mutex
    double decodeMsSum = 0.0;
    uint64_t decodeMsCount = 0;
    double seekMsSum = 0.0;
    uint64_t seekMsCount = 0;
    double convertMsSum = 0.0;
    double mipMsSum = 0.0;
    double submitMsSum = 0.0;
    double uploadLatencyMsSum = 0.0;
    uint64_t uploadMsCount = 0;

    ~Video() {
        if (worker.joinable()) worker.join();
        if (pkt) av_packet_free(&pkt);
        if (frame) av_frame_free(&frame);
        if (swFrame) av_frame_free(&swFrame);
        if (sws) sws_freeContext(sws);
        if (dec) avcodec_free_context(&dec);
        if (fmt) avformat_close_input(&fmt);
    }
};

}  // namespace

struct VideoTextureService::Impl : public std::enable_shared_from_this<VideoTextureService::Impl> {
    VulkanApp* app = nullptr;
    TextureArrayManager* arrays = nullptr;
    bool initialized = false;
    // Read by worker threads (worker loop, deferred upload callbacks) and
    // written once by shutdown(), so it must be atomic.
    std::atomic<bool> alive{true};
    bool visible = false;  // main-thread visibility gate (R7); read by updateVideo
    bool deterministicMode = false;
    bool detSavedVisible = false;

    std::vector<std::unique_ptr<Video>> videos;

    // Stable upload identity (R10): deferred callbacks resolve the video by id
    // instead of the vector index, so a load/unload between submit and fence
    // retirement cannot release the wrong clip's staging slot. Videos stay
    // alive in `retired` until the Impl is destroyed, and the map is only
    // erased once the clip has no uploads in flight, so a resolved pointer is
    // always valid. Access from deferred (possibly worker-thread) callbacks is
    // serialized by `idMutex`.
    std::mutex idMutex;
    std::unordered_map<uint64_t, Video*> idVideos;
    uint64_t nextVideoId = 1;

    // compute pipeline, shared by every video
    VkDescriptorSetLayout descLayout = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;

    // Dedicated video texture array: slotCount logical slots, each owning
    // kLayerRing physical RGBA8 layers with a mip chain (capped by kMaxMips),
    // sampled by the video layer renderer. Each clip owns one logical slot and
    // materials reference it through textureIndex; the material texture arrays
    // are never touched by the video path. Frames sample the physical layer
    // published by the newest completed upload, uploads write the next free
    // ring layer (R8).
    uint32_t slotCount = 0;
    static constexpr uint32_t kMaxSlots = 32;
    static constexpr uint32_t kRing = VideoTextureService::kLayerRing;
    static constexpr uint32_t kMaxLayers = kMaxSlots * kRing;
    // Active owner of each logical slot (main thread only). A deferred unload
    // clear only primes a slot no new clip has claimed since.
    std::array<uint64_t, kMaxSlots> slotOwner{};
    // Physical layer currently sampled per logical slot (physical =
    // logical*kRing + ring). Written by updateVideo() on the main thread,
    // read by sampleLayer()/previews, so it must be atomic.
    std::array<std::atomic<uint32_t>, kMaxSlots> slotCurrentRing{};
    // The displaced-SDF raymarch samples heavily minified levels; more than
    // 8 levels (1024² -> 8×8) only adds blits/barriers without visible gain.
    static constexpr uint32_t kMaxMips = 8;
    TextureImage videoArray;
    VkSampler videoSampler = VK_NULL_HANDLE;
    // Derived roughness for the same slots/layers: one R8_UNORM channel, one
    // mip. The sampled array view remaps (R,R,R,R), so the shape shaders keep
    // reading `.a` for roughness while storage views keep the identity mapping.
    TextureImage derivedArray;
    std::array<VkImageView, kMaxLayers> derivedStorageViews{};
    std::array<VkImageView, kMaxLayers> derivedPreviewViews{};
    std::array<ImTextureID, kMaxLayers> derivedPreviews{};
    std::array<VkImageLayout, kMaxLayers> derivedLayouts{};
    std::array<VkImageView, kMaxLayers> slotStorageViews{};
    std::array<VkImageView, kMaxLayers> slotPreviewViews{};
    std::array<ImTextureID, kMaxLayers> slotPreviews{};
    std::array<VkImageLayout, kMaxLayers> slotLayouts{};
    uint32_t videoWidth = 0;
    uint32_t videoHeight = 0;
    uint32_t videoMips = 1;
    // Persistent upload timeline (R8): each upload signals the next value and
    // the frame that first samples the published layer waits on it, replacing
    // the per-upload binary semaphore that used to serialize the next frame.
    VkSemaphore uploadTimeline = VK_NULL_HANDLE;
    uint64_t nextUploadValue = 1;  // main thread only
    // One frame-timeline value per update() (main thread). submitUpload waits
    // on the newest entry: uploads are submitted on the graphics queue after
    // the current frame, so that wait is already satisfied by queue order and
    // therefore free, while it still proves that no in-flight frame can be
    // sampling any layer the upload overwrites (publication lag makes an older
    // history entry unsafe: a layer can stay current longer than kRing frames).
    std::array<uint64_t, kRing> frameTimelineHistory{};
    uint32_t frameTimelineCursor = 0;
    uint32_t frameTimelineCount = 0;
    // VULKAN_VIDEO_HASH=1: read mip 0 and mip 2 of slot 0 back and hash them.

    std::vector<std::unique_ptr<Video>> retired;  // unloaded clips freed at shutdown

    // Backend probe: one cached hardware device per usable backend, best first.
    // Creating a device is not proof that a codec can decode with it (Vulkan
    // Video advertises AV_PIX_FMT_VULKAN even when VK_KHR_video_decode_queue is
    // missing, and libavcodec then falls back to software silently), so the
    // backend is confirmed per clip from the negotiated pixel format.
    std::vector<std::pair<AVHWDeviceType, AVBufferRef*>> hwCandidates;
    std::string backendName = "software";

    // configuration (env overrides)
    std::string backendPreference = "auto";
    bool debugLog = false;
    bool benchPending = false;
    double diagTimer = 0.0;

    ~Impl() {
        for (auto& candidate : hwCandidates) {
            if (candidate.second) av_buffer_unref(&candidate.second);
        }
        hwCandidates.clear();
    }

    // ── small helpers ─────────────────────────────────────────────────────
    int64_t secondsToPts(const Video& v, double seconds) const {
        const double tick = (v.timeBase.num > 0 && v.timeBase.den > 0) ? av_q2d(v.timeBase) : (1.0 / 30.0);
        return static_cast<int64_t>(std::llround(seconds / std::max(1e-9, tick)));
    }

    double ptsToSeconds(const Video& v, int64_t pts) const {
        const double tick = (v.timeBase.num > 0 && v.timeBase.den > 0) ? av_q2d(v.timeBase) : (1.0 / 30.0);
        return static_cast<double>(pts) * tick;
    }

    int64_t frameTicks(const Video& v) const {
        const double tick = (v.timeBase.num > 0 && v.timeBase.den > 0) ? av_q2d(v.timeBase) : (1.0 / 30.0);
        return std::max<int64_t>(1, static_cast<int64_t>(std::llround(v.frameDuration / std::max(1e-9, tick))));
    }

    bool requestSuperseded(Video& v, uint64_t seq) {
        std::lock_guard<std::mutex> lk(v.mutex);
        return !alive || v.quit || v.requestSeq != seq;
    }

    // ── upload identity (R10) ─────────────────────────────────────────────
    void registerVideo(Video& v) {
        std::lock_guard<std::mutex> lk(idMutex);
        v.id = nextVideoId++;
        idVideos.emplace(v.id, &v);
        slotOwner[v.slot] = v.id;
    }

    // Resolve a deferred callback's video. Returns nullptr once the clip was
    // retired (its uploads drained and its layer released) or the service shut
    // down; the Video object itself stays alive in `retired` until ~Impl, so a
    // returned pointer is always dereferenceable.
    Video* findVideo(uint64_t id) {
        std::lock_guard<std::mutex> lk(idMutex);
        const auto it = idVideos.find(id);
        return it == idVideos.end() ? nullptr : it->second;
    }

    void forgetVideo(Video& v) {
        std::lock_guard<std::mutex> lk(idMutex);
        idVideos.erase(v.id);
    }

    // Release one queued published frame back to the worker. Caller holds the
    // video mutex; the notification is deferred to the caller's exit so a
    // batch of drops wakes the worker once.
    static void releasePublished(Video& v, const Video::PublishedFrame& frame) {
        if (frame.slot >= 0 && frame.slot < kSlots) v.slotInUse[frame.slot] = false;
    }

    // Main-thread retire pump: a clip unloaded while an upload was still in
    // flight is cleared to black only after that upload retired, and only if
    // no new clip claimed the layer since. This is the "guard unloadVideo
    // against in-flight uploads" half of R10: no permanent staging-slot leak,
    // no black clear racing an upload, and no clear wiping a newer clip.
    void pumpRetired() {
        for (auto& video : retired) {
            if (!video || !video->primePending) continue;
            bool drained = false;
            {
                std::lock_guard<std::mutex> lk(video->mutex);
                drained = video->uploadsInFlight == 0;
            }
            if (!drained) continue;
            if (video->slot < slotCount && slotOwner[video->slot] == 0) primeSlot(video->slot);
            video->primePending = false;
            forgetVideo(*video);
        }
    }

    void log(const std::string& msg) const { std::cout << "[VideoTexture] " << msg << std::endl; }
    void warn(const std::string& msg) const { std::cerr << "[VideoTexture] " << msg << std::endl; }

    // ── backend probe: Vulkan Video, then VAAPI, then software ────────────
    static const char* backendLabel(AVHWDeviceType type) {
        switch (type) {
            case AV_HWDEVICE_TYPE_VULKAN: return "vulkan-video";
            case AV_HWDEVICE_TYPE_VAAPI: return "vaapi";
            default: return "software";
        }
    }

    static std::string firstRenderNode() {
        std::error_code ec;
        for (int i = 128; i < 136; ++i) {
            const std::string candidate = "/dev/dri/renderD" + std::to_string(i);
            if (std::filesystem::exists(candidate, ec)) return candidate;
        }
        return {};
    }

    // Creates (and caches) one hardware device context. Whether a codec can
    // actually decode with it is decided later, per clip, in openDecoder().
    bool addCandidate(AVHWDeviceType type, const char* device, std::string* error) {
        for (auto& candidate : hwCandidates) {
            if (candidate.first == type) return true;
        }
        AVBufferRef* ref = nullptr;
        const int rc = av_hwdevice_ctx_create(&ref, type, device, nullptr, 0);
        if (rc < 0) {
            if (error) {
                char err[AV_ERROR_MAX_STRING_SIZE] = {0};
                av_strerror(rc, err, sizeof(err));
                *error = err;
            }
            if (ref) av_buffer_unref(&ref);
            return false;
        }
        hwCandidates.emplace_back(type, ref);
        return true;
    }

    void probeBackend() {
        auto add = [&](AVHWDeviceType type) -> bool {
            std::string node;
            if (type == AV_HWDEVICE_TYPE_VAAPI) {
                node = firstRenderNode();
                if (node.empty()) {
                    log("hardware decode backend 'vaapi' unavailable: no /dev/dri/renderD* node");
                    return false;
                }
            }
            std::string error;
            if (!addCandidate(type, node.empty() ? nullptr : node.c_str(), &error)) {
                log(std::string("hardware decode backend '") + backendLabel(type) + "' unavailable: " + error);
                return false;
            }
            return true;
        };

        if (backendPreference == "software") {
            log("decode backend forced to software (VULKAN_VIDEO_BACKEND=software)");
        } else {
            const bool autoSelect = backendPreference.empty() || backendPreference == "auto";
            if (autoSelect || backendPreference == "vulkan") add(AV_HWDEVICE_TYPE_VULKAN);
            if (autoSelect || backendPreference == "vaapi") add(AV_HWDEVICE_TYPE_VAAPI);
        }

        if (hwCandidates.empty()) {
            backendName = "software";
            log("decode backend: software");
        } else {
            std::string list;
            for (const auto& candidate : hwCandidates) {
                if (!list.empty()) list += ", ";
                list += backendLabel(candidate.first);
            }
            backendName = backendLabel(hwCandidates.front().first);
            log("decode backend candidates: " + list + " (confirmed per clip, software fallback)");
        }
    }

    bool codecHwConfig(const AVCodec* codec, AVHWDeviceType type, const AVCodecHWConfig** out) const {
        for (int i = 0;; ++i) {
            const AVCodecHWConfig* config = avcodec_get_hw_config(codec, i);
            if (!config) return false;
            if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) && config->device_type == type) {
                if (out) *out = config;
                return true;
            }
        }
    }

    // Opens a decoder and confirms with the first decoded frame that the
    // hardware path really engages. libavcodec reports the requested hardware
    // pixel format right after avcodec_open2 even when the hwaccel cannot be
    // initialised (e.g. Vulkan Video without VK_KHR_video_decode_queue); it
    // then falls back to software on the first frame. The frame format is the
    // first reliable proof. The stream is rewound afterwards.
    bool probeHardwareFrame(Video& v, const AVCodecHWConfig* config) {
        AVFrame* frame = av_frame_alloc();
        AVPacket* pkt = av_packet_alloc();
        if (!frame || !pkt) {
            av_frame_free(&frame);
            av_packet_free(&pkt);
            return false;
        }
        bool hardware = false;
        while (!hardware) {
            const int readRc = av_read_frame(v.fmt, pkt);
            if (readRc < 0) break;
            if (pkt->stream_index != v.streamIndex) {
                av_packet_unref(pkt);
                continue;
            }
            const bool sent = avcodec_send_packet(v.dec, pkt) >= 0;
            av_packet_unref(pkt);
            if (!sent) break;
            const int rc = avcodec_receive_frame(v.dec, frame);
            if (rc == 0) {
                hardware = (frame->format == config->pix_fmt);
                av_frame_unref(frame);
                break;
            }
            if (rc != AVERROR(EAGAIN)) break;
        }
        avcodec_flush_buffers(v.dec);
        av_seek_frame(v.fmt, v.streamIndex, 0, AVSEEK_FLAG_BACKWARD);
        av_frame_free(&frame);
        av_packet_free(&pkt);
        return hardware;
    }

    // ── video array + slot priming ────────────────────────────────────────
    // The video array is dedicated to clips: slotCount RGBA8 layers, with a
    // mip chain capped at kMaxMips, sampled by the video layer renderer.
    // Materials of kind Video reference a slot through textureIndex; the
    // material texture arrays are untouched.
    bool createVideoArray(uint32_t width, uint32_t height) {
        videoWidth = std::max(1u, width);
        videoHeight = std::max(1u, height);
        // Mip chain. The frame is uploaded into the base level and the chain
        // is regenerated on the same upload command buffer, so sampling
        // minified video (the displaced-SDF shape raymarches) filters instead
        // of aliasing single texels. Cap at kMaxMips: 1024² stops at 8×8,
        // because lower levels are never sampled and every extra level costs
        // two barriers plus a blit per uploaded frame.
        videoMips = 1;
        for (uint32_t dim = std::max(videoWidth, videoHeight); dim > 1; dim >>= 1)
            ++videoMips;
        videoMips = std::min(videoMips, kMaxMips);

        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
        imageInfo.extent = {videoWidth, videoHeight, 1};
        imageInfo.mipLevels = videoMips;
        imageInfo.arrayLayers = slotCount * kRing;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                          VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        app->createImageWithVma(imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, videoArray.image,
                                videoArray.allocation, memory, "VideoTextureService: video array");
        if (videoArray.image == VK_NULL_HANDLE) return false;
        videoArray.mipLevels = videoMips;

        VkImageViewCreateInfo arrayView{};
        arrayView.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        arrayView.image = videoArray.image;
        arrayView.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        arrayView.format = VK_FORMAT_R8G8B8A8_UNORM;
        arrayView.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, videoMips, 0, slotCount * kRing};
        if (vkCreateImageView(app->getDevice(), &arrayView, nullptr, &videoArray.view) != VK_SUCCESS) return false;
        app->resources.addImageView(videoArray.view, "VideoTextureService: video array view");

        // Derived roughness array (same logical slots and physical layers, R8,
        // base level only). The sampled view remaps every channel to R so `.a`
        // reads roughness; the per-layer storage views below keep the identity
        // mapping for imageStore.
        VkImageCreateInfo derivedInfo = imageInfo;
        derivedInfo.format = VK_FORMAT_R8_UNORM;
        derivedInfo.mipLevels = 1;
        derivedInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                            VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        app->createImageWithVma(derivedInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, derivedArray.image,
                                derivedArray.allocation, memory, "VideoTextureService: derived roughness array");
        if (derivedArray.image == VK_NULL_HANDLE) return false;
        derivedArray.mipLevels = 1;

        VkImageViewCreateInfo derivedView = arrayView;
        derivedView.image = derivedArray.image;
        derivedView.format = VK_FORMAT_R8_UNORM;
        derivedView.components = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R,
                                  VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R};
        derivedView.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, slotCount * kRing};
        if (vkCreateImageView(app->getDevice(), &derivedView, nullptr, &derivedArray.view) != VK_SUCCESS) return false;
        app->resources.addImageView(derivedArray.view, "VideoTextureService: derived roughness array view");

        for (uint32_t i = 0; i < slotCount * kRing; ++i) {
            VkImageViewCreateInfo slotView{};
            slotView.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            slotView.image = videoArray.image;
            slotView.viewType = VK_IMAGE_VIEW_TYPE_2D;
            slotView.format = VK_FORMAT_R8G8B8A8_UNORM;
            slotView.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, i, 1};
            if (vkCreateImageView(app->getDevice(), &slotView, nullptr, &slotStorageViews[i]) != VK_SUCCESS) return false;
            app->resources.addImageView(slotStorageViews[i], "VideoTextureService: slot storage view");

            VkImageViewCreateInfo derivedSlotView = slotView;
            derivedSlotView.image = derivedArray.image;
            derivedSlotView.format = VK_FORMAT_R8_UNORM;  // identity mapping: imageStore writes R
            if (vkCreateImageView(app->getDevice(), &derivedSlotView, nullptr, &derivedStorageViews[i]) != VK_SUCCESS)
                return false;
            app->resources.addImageView(derivedStorageViews[i], "VideoTextureService: derived slot storage view");

            slotLayouts[i] = VK_IMAGE_LAYOUT_UNDEFINED;
            derivedLayouts[i] = VK_IMAGE_LAYOUT_UNDEFINED;
        }
        for (uint32_t slot = 0; slot < slotCount; ++slot) {
            slotCurrentRing[slot].store(0, std::memory_order_relaxed);
            primeSlot(slot);
        }

        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        // The mip chain is regenerated with every uploaded frame. Linear mip
        // filtering removes the texel static from minified video; the color and
        // height paths can also select explicit LODs for a stable bump field.
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        // Wrap: video materials project UVs from world position (triplanar /
        // SDF-spherical), so coordinates outside [0,1] must tile the clip.
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.maxLod = static_cast<float>(videoMips - 1);
        if (vkCreateSampler(app->getDevice(), &samplerInfo, nullptr, &videoSampler) != VK_SUCCESS) {
            warn("failed to create the video array sampler");
            return false;
        }
        app->resources.addSampler(videoSampler, "VideoTextureService: video sampler");
        return true;
    }

    // Clear every physical ring layer of one logical slot to opaque black and
    // leave it sampleable. A material pointing at an empty/loading slot
    // therefore samples a defined color that contributes nothing to the layer
    // blend. The slot's sampled ring layer resets to the base layer; a clip
    // that reuses the slot starts from a fully cleared ring.
    void primeSlot(uint32_t slot) {
        if (videoArray.image == VK_NULL_HANDLE || slot >= slotCount) return;
        app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
            for (uint32_t ring = 0; ring < kRing; ++ring) {
                const uint32_t layer = slot * kRing + ring;
                app->recordTransitionImageLayoutLayer(cmd, videoArray.image, VK_FORMAT_R8G8B8A8_UNORM,
                                                      slotLayouts[layer], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                                      videoMips, layer, 1);
                VkImageSubresourceRange range{};
                range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                range.baseMipLevel = 0;
                range.levelCount = videoMips;
                range.baseArrayLayer = layer;
                range.layerCount = 1;
                VkClearColorValue value{};
                value.float32[0] = 0.0f;
                value.float32[1] = 0.0f;
                value.float32[2] = 0.0f;
                value.float32[3] = 1.0f;
                vkCmdClearColorImage(cmd, videoArray.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
                app->recordTransitionImageLayoutLayer(cmd, videoArray.image, VK_FORMAT_R8G8B8A8_UNORM,
                                                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, videoMips, layer, 1);

                // Neutral derived map: mid roughness, so an unloaded slot
                // contributes no fake gloss or relief.
                app->recordTransitionImageLayoutLayer(cmd, derivedArray.image, VK_FORMAT_R8_UNORM,
                                                      derivedLayouts[layer], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                                      1, layer, 1);
                VkImageSubresourceRange derivedRange{};
                derivedRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                derivedRange.baseMipLevel = 0;
                derivedRange.levelCount = 1;
                derivedRange.baseArrayLayer = layer;
                derivedRange.layerCount = 1;
                VkClearColorValue derivedValue{};
                derivedValue.float32[0] = 0.5f;
                vkCmdClearColorImage(cmd, derivedArray.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &derivedValue,
                                     1, &derivedRange);
                app->recordTransitionImageLayoutLayer(cmd, derivedArray.image, VK_FORMAT_R8_UNORM,
                                                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, layer, 1);
                slotLayouts[layer] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                derivedLayouts[layer] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            }
        });
        slotCurrentRing[slot].store(0, std::memory_order_release);
    }

    // ── open / decode (worker thread, plus startup benchmark while idle) ──
    bool openDecoder(Video& v) {
        if (avformat_open_input(&v.fmt, v.path.c_str(), nullptr, nullptr) < 0) {
            warn("cannot open " + v.path);
            return false;
        }
        if (avformat_find_stream_info(v.fmt, nullptr) < 0) {
            warn("no stream info in " + v.path);
            return false;
        }
        const AVCodec* codec = nullptr;
        v.streamIndex = av_find_best_stream(v.fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if (v.streamIndex < 0 || !codec) {
            warn("no video stream in " + v.path);
            return false;
        }
        AVStream* stream = v.fmt->streams[v.streamIndex];
        v.timeBase = stream->time_base;
        v.startPts = (stream->start_time != AV_NOPTS_VALUE) ? stream->start_time : 0;

        v.dec = avcodec_alloc_context3(codec);
        if (!v.dec) return false;
        if (avcodec_parameters_to_context(v.dec, stream->codecpar) < 0) return false;

        // Hardware decode: try the cached devices in preference order and keep
        // the first that is actually used. libavcodec opens a decoder even when
        // the hardware format cannot be initialised (it silently negotiates a
        // software format instead), so the negotiated pixel format is the only
        // reliable indication of the backend that will decode the clip.
        AVHWDeviceType chosenType = AV_HWDEVICE_TYPE_NONE;
        std::vector<AVHWDeviceType> unusable;
        for (const auto& candidate : hwCandidates) {
            const AVCodecHWConfig* config = nullptr;
            if (!codecHwConfig(codec, candidate.first, &config)) continue;
            avcodec_free_context(&v.dec);
            v.dec = avcodec_alloc_context3(codec);
            if (!v.dec) return false;
            if (avcodec_parameters_to_context(v.dec, stream->codecpar) < 0) return false;
            v.dec->pix_fmt = config->pix_fmt;
            v.dec->hw_device_ctx = av_buffer_ref(candidate.second);
            if (!v.dec->hw_device_ctx) continue;
            const bool openedOk = avcodec_open2(v.dec, codec, nullptr) >= 0;
            const bool negotiatedHardware = openedOk && v.dec->hw_device_ctx != nullptr &&
                                            v.dec->pix_fmt == config->pix_fmt;
            const bool usingHardware = negotiatedHardware && probeHardwareFrame(v, config);
            if (usingHardware) {
                chosenType = candidate.first;
                break;
            }
            std::string reason;
            if (negotiatedHardware) {
                reason = "advertised but fell back to software for " +
                         std::string(avcodec_get_name(codec->id)) + ", trying the next backend";
            } else {
                reason = "cannot decode " + std::string(avcodec_get_name(codec->id)) +
                         " on this device, trying the next backend";
            }
            warn(std::string("hardware decode backend '") + backendLabel(candidate.first) + "' " + reason);
            unusable.push_back(candidate.first);
        }
        if (chosenType == AV_HWDEVICE_TYPE_NONE) {
            avcodec_free_context(&v.dec);
            v.dec = avcodec_alloc_context3(codec);
            if (!v.dec) return false;
            if (avcodec_parameters_to_context(v.dec, stream->codecpar) < 0) return false;
            if (avcodec_open2(v.dec, codec, nullptr) < 0) {
                warn("cannot open decoder for " + v.path);
                return false;
            }
        }
        // Drop candidates that failed for this codec: later clips would only
        // repeat an initialisation that cannot succeed (and log the same
        // failure again).
        for (AVHWDeviceType type : unusable) {
            for (size_t i = 0; i < hwCandidates.size(); ++i) {
                if (hwCandidates[i].first != type) continue;
                if (hwCandidates[i].second) av_buffer_unref(&hwCandidates[i].second);
                hwCandidates.erase(hwCandidates.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
        v.hwDecode = chosenType != AV_HWDEVICE_TYPE_NONE;
        v.st.backend = v.hwDecode ? backendLabel(chosenType) : "software";
        v.st.codec = avcodec_get_name(codec->id);

        const AVRational guessed = av_guess_frame_rate(v.fmt, stream, nullptr);
        const double fps = (guessed.num > 0 && guessed.den > 0) ? av_q2d(guessed) : 0.0;
        v.st.fps = fps;
        v.frameDuration = (fps > 0.01) ? 1.0 / fps : (1.0 / 30.0);
        if (stream->duration != AV_NOPTS_VALUE && stream->duration > 0) {
            v.st.duration = stream->duration * av_q2d(stream->time_base);
        } else if (v.fmt->duration != AV_NOPTS_VALUE && v.fmt->duration > 0) {
            v.st.duration = static_cast<double>(v.fmt->duration) / AV_TIME_BASE;
        }
        v.st.frameCount = (stream->nb_frames > 0)
                              ? static_cast<int64_t>(stream->nb_frames)
                              : static_cast<int64_t>(std::max(0.0, v.st.duration) / std::max(0.01, v.frameDuration));
        v.st.compressedBytes = fileBytes(v.path);

        int64_t keyframes = 0;
#if LIBAVFORMAT_VERSION_INT >= AV_VERSION_INT(60, 15, 100)
        // FFmpeg 6.1+: the seek index is behind accessors instead of AVStream fields
        const int entries = avformat_index_get_entries_count(stream);
        for (int i = 0; i < entries; ++i) {
            const AVIndexEntry* entry = avformat_index_get_entry(stream, i);
            if (entry && (entry->flags & AVINDEX_KEYFRAME)) ++keyframes;
        }
#else
        for (unsigned i = 0; i < stream->nb_index_entries; ++i) {
            if (stream->index_entries[i].flags & AVINDEX_KEYFRAME) ++keyframes;
        }
#endif
        v.st.keyframeCount = keyframes;

        const AVCodecParameters* par = stream->codecpar;
        if (par->width <= 0 || par->height <= 0 || (par->width % 2) || (par->height % 2)) {
            warn("unsupported frame geometry (4:2:0 needs even dimensions) in " + v.path);
            return false;
        }
        v.width = par->width;
        v.height = par->height;
        v.chromaWidth = v.width / 2;
        v.chromaHeight = v.height / 2;
        v.packedBytes = static_cast<int64_t>(v.width) * (v.height + v.chromaHeight);
        v.st.width = v.width;
        v.st.height = v.height;

        ColourConversion colour;
        colour.build(par->color_space, par->color_range);
        v.pc.lumaWidth = v.width;
        v.pc.lumaHeight = v.height;
        v.pc.chromaWidth = v.chromaWidth;
        v.pc.chromaHeight = v.chromaHeight;
        v.pc.dstWidth = static_cast<int32_t>(videoWidth);
        v.pc.dstHeight = static_cast<int32_t>(videoHeight);
        for (int r = 0; r < 3; ++r) {
            v.pc.offset[r] = colour.offset[r];
            v.pc.matrixRow0[r] = colour.matrix[0][r];
            v.pc.matrixRow1[r] = colour.matrix[1][r];
            v.pc.matrixRow2[r] = colour.matrix[2][r];
        }

        v.frame = av_frame_alloc();
        v.swFrame = av_frame_alloc();
        v.pkt = av_packet_alloc();
        return v.frame && v.swFrame && v.pkt;
    }

    // Bring the decoded frame into CPU memory as 8-bit 4:2:0 (nv12 or yuv420p).
    bool downloadFrame(Video& v) {
        AVFrame* src = v.frame;
        const bool isPlanar420 = src->format == AV_PIX_FMT_YUV420P || src->format == AV_PIX_FMT_NV12;
        if (v.hwDecode && !isPlanar420) {
            av_frame_unref(v.swFrame);
            if (av_hwframe_transfer_data(v.swFrame, src, 0) < 0) {
                warn("hardware frame download failed on " + v.path);
                return false;
            }
            v.swFrame->pts = src->best_effort_timestamp;
            return true;
        }
        if (!isPlanar420) {
            // rare software formats (yuvj420p, 10-bit, ...): convert to yuv420p
            if (!v.sws) {
                v.sws = sws_getContext(src->width, src->height, static_cast<AVPixelFormat>(src->format),
                                       src->width, src->height, AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
                if (!v.sws) return false;
            }
            av_frame_unref(v.swFrame);
            v.swFrame->format = AV_PIX_FMT_YUV420P;
            v.swFrame->width = src->width;
            v.swFrame->height = src->height;
            if (av_frame_get_buffer(v.swFrame, 32) < 0) return false;
            sws_scale(v.sws, src->data, src->linesize, 0, src->height, v.swFrame->data, v.swFrame->linesize);
            v.swFrame->pts = src->best_effort_timestamp;
            return true;
        }
        if (src != v.swFrame) {
            av_frame_unref(v.swFrame);
            if (av_frame_ref(v.swFrame, src) < 0) return false;
            v.swFrame->pts = src->best_effort_timestamp;
        }
        return true;
    }

    // Pack a 4:2:0 frame into the layout the compute shader expects: luma rows,
    // then rows of interleaved U/V pairs (NV12 byte layout). Planar frames are
    // interleaved here; NV12 frames copy row-wise.
    bool packFrame(const Video& v, const AVFrame* f, uint8_t* dst) const {
        const int w = v.width;
        const int h = v.height;
        const int cw = v.chromaWidth;
        const int ch = v.chromaHeight;
        if (f->linesize[0] < 0) return false;
        for (int y = 0; y < h; ++y) {
            std::memcpy(dst + static_cast<size_t>(y) * w, f->data[0] + static_cast<size_t>(y) * f->linesize[0], w);
        }
        uint8_t* chroma = dst + static_cast<size_t>(h) * w;
        if (f->format == AV_PIX_FMT_NV12) {
            if (f->linesize[1] < 0) return false;
            for (int y = 0; y < ch; ++y) {
                std::memcpy(chroma + static_cast<size_t>(y) * w, f->data[1] + static_cast<size_t>(y) * f->linesize[1], w);
            }
        } else {
            if (f->linesize[1] < 0 || f->linesize[2] < 0) return false;
            for (int y = 0; y < ch; ++y) {
                const uint8_t* u = f->data[1] + static_cast<size_t>(y) * f->linesize[1];
                const uint8_t* vv = f->data[2] + static_cast<size_t>(y) * f->linesize[2];
                uint8_t* out = chroma + static_cast<size_t>(y) * w;
                for (int x = 0; x < cw; ++x) {
                    out[2 * x] = u[x];
                    out[2 * x + 1] = vv[x];
                }
            }
        }
        return true;
    }

    // Decode forward until a frame at or after `target` is available; it lands
    // in v.swFrame. A superseding request does not throw the work away: a small
    // forward update keeps the current target so the frame already in flight is
    // published, then the worker serves the newest target. A backwards target
    // (loop wrap) or a jump beyond `forwardLimit` is handed back to the caller,
    // which seeks. Returns false on EOF/error or when the target outruns the
    // decoder.
    bool decodeUntil(Video& v, int64_t& target, uint64_t& seq, bool checkSupersede, bool& superseded, int64_t forwardLimit, uint64_t* decodedCount = nullptr) {
        superseded = false;
        // Bound a single chase to this many seconds of video: a very high
        // playback rate must not trap the worker in an endless decode.
        const int64_t maxChase = std::max<int64_t>(1, static_cast<int64_t>(std::llround(4.0 / std::max(1e-9, v.frameDuration))));
        int64_t chaseFrames = 0;
        while (true) {
            if (checkSupersede && requestSuperseded(v, seq)) {
                int64_t newest = 0;
                {
                    std::lock_guard<std::mutex> g(v.mutex);
                    if (!alive || v.quit) {
                        superseded = true;
                        return false;
                    }
                    newest = v.requestPts;
                    seq = v.requestSeq;
                    v.servedSeq = seq;
                }
                // Only hand the request back when the clock moved backwards
                // (loop wrap) or jumped beyond the forward-decode budget. A
                // small forward update keeps the current target: finish the
                // frame already being decoded, publish it, then serve the
                // newest request. Chasing the moving target here made a 60 fps
                // clip decode the whole backlog between two publications.
                if (newest < target ||
                    (forwardLimit > 0 && (newest - target) > forwardLimit)) {
                    target = newest;
                    superseded = true;
                    return false;
                }
            }
            if (v.flushSent && v.eof) return false;
            if (chaseFrames > maxChase) {
                // Hand the current clock back to the caller; its gap to
                // positionPts decides whether the next step seeks.
                std::lock_guard<std::mutex> g(v.mutex);
                target = v.requestPts;
                superseded = true;
                return false;
            }

            int ret = avcodec_receive_frame(v.dec, v.frame);
            if (ret == 0) {
                ++chaseFrames;
                int64_t pts = v.frame->best_effort_timestamp;
                if (pts == AV_NOPTS_VALUE) {
                    v.fallbackPts += frameTicks(v);
                    pts = v.fallbackPts;
                } else {
                    v.fallbackPts = pts;
                }
                if (pts >= target) {
                    if (!downloadFrame(v)) {
                        av_frame_unref(v.frame);
                        return false;
                    }
                    v.swFrame->pts = pts;
                    if (decodedCount) ++(*decodedCount);
                    return true;
                }
                av_frame_unref(v.frame);
                continue;
            }
            if (ret == AVERROR(EAGAIN)) {
                const int read = av_read_frame(v.fmt, v.pkt);
                if (read < 0) {
                    if (!v.flushSent) {
                        avcodec_send_packet(v.dec, nullptr);
                        v.flushSent = true;
                        continue;
                    }
                    v.eof = true;
                    return false;
                }
                if (v.pkt->stream_index == v.streamIndex) {
                    const int sent = avcodec_send_packet(v.dec, v.pkt);
                    av_packet_unref(v.pkt);
                    if (sent < 0 && sent != AVERROR(EAGAIN)) return false;
                } else {
                    av_packet_unref(v.pkt);
                }
                continue;
            }
            if (ret == AVERROR_EOF) {
                v.eof = true;
                return false;
            }
            char err[AV_ERROR_MAX_STRING_SIZE] = {0};
            av_strerror(ret, err, sizeof(err));
            warn("decode error on " + v.path + ": " + err);
            return false;
        }
    }

    bool seekTo(Video& v, int64_t target) {
        if (av_seek_frame(v.fmt, v.streamIndex, target, AVSEEK_FLAG_BACKWARD) < 0) {
            warn("seek failed on " + v.path);
            return false;
        }
        avcodec_flush_buffers(v.dec);
        v.eof = false;
        v.flushSent = false;
        {
            // R10: count only seeks that actually executed (worker needSeek
            // branch or an explicit seek), never a superseded request.
            std::lock_guard<std::mutex> lk(v.mutex);
            ++v.st.seeks;
        }
        return true;
    }

    bool acquireSlot(Video& v, int& outSlot) {
        std::unique_lock<std::mutex> lk(v.mutex);
        while (alive && !v.quit) {
            for (int i = 0; i < kSlots; ++i) {
                const int idx = (v.slotCursor + i) % kSlots;
                if (!v.slotInUse[idx]) {
                    v.slotInUse[idx] = true;
                    v.slotCursor = (idx + 1) % kSlots;
                    outSlot = idx;
                    return true;
                }
            }
            // A newer request may have arrived while this frame waited for a
            // staging slot. Publish it anyway: dropping it here let a fast
            // clock (60 fps clips) supersede every attempt before any frame
            // could reach the GPU, freezing the clip on one image. The newer
            // request is served immediately after this publish.
            v.slotCv.wait_for(lk, std::chrono::milliseconds(5));
        }
        return false;
    }

    // Non-blocking variant for the loop-cache fast path (R9): a cache hit is a
    // latency win, never a reason for the worker to wait for the GPU.
    bool tryAcquireSlot(Video& v, int& outSlot) {
        std::lock_guard<std::mutex> lk(v.mutex);
        if (!alive || v.quit) return false;
        for (int i = 0; i < kSlots; ++i) {
            const int idx = (v.slotCursor + i) % kSlots;
            if (!v.slotInUse[idx]) {
                v.slotInUse[idx] = true;
                v.slotCursor = (idx + 1) % kSlots;
                outSlot = idx;
                return true;
            }
        }
        return false;
    }

    void workerLoop(Video* vp) {
        Video& v = *vp;
        std::unique_lock<std::mutex> lk(v.mutex);
        int64_t positionPts = INT64_MIN;  // pts of the last decoded frame
        std::vector<uint8_t> scratch;
        while (alive && !v.quit) {
            v.requestCv.wait(lk, [&] { return !alive || v.quit || (v.hasRequest && v.requestSeq != v.servedSeq); });
            if (!alive || v.quit) break;
            uint64_t seq = v.requestSeq;
            int64_t target = v.requestPts;
            const bool forced = v.forceSeek;
            const bool looping = v.st.looping;
            v.forceSeek = false;
            v.servedSeq = seq;
            v.st.decodePending = true;
            const double requestStart = nowMs();
            lk.unlock();
            v.workerBusy.store(true, std::memory_order_release);

            bool superseded = false;
            bool published = false;
            // A forward target within this time budget is reached by decoding
            // forward (sequential decode is ~6 ms/frame); a real seek costs
            // ~90 ms, so seeking for a handful of frames is far more expensive
            // than decoding them. The clock advances while a request is being
            // served, so a tight budget made the worker seek on essentially
            // every request, which is what dragged playback behind real time.
            const int64_t jump = std::max<int64_t>(frameTicks(v), static_cast<int64_t>(std::llround(0.5 / std::max(1e-9, av_q2d(v.timeBase)))));
            // A backwards target up to one frame behind the decoder position is
            // covered by decoding the next frame, not by a keyframe seek. This
            // small tolerance removes the seek storm where every other request
            // landed just behind the frame the worker had decoded ahead to
            // (each such seek costs ~0.1-0.4 s and was the main source of the
            // observed playback lag). Real backwards jumps (loop wrap, user
            // seek) are still handed to seekTo().
            const int64_t frameTol = std::max<int64_t>(1, frameTicks(v));
            const bool slightlyBehind = positionPts != INT64_MIN && target < positionPts &&
                                        (positionPts - target) <= frameTol;
            const bool needSeek = forced || positionPts == INT64_MIN ||
                                  (target < positionPts && !slightlyBehind) ||
                                  (target - positionPts) > jump;

            // R9 loop prefetch: when a backwards jump lands on the cached
            // loop-start frame, publish it straight from CPU memory (one
            // non-blocking staging slot, never a wait) and continue with the
            // seek below so the frames that follow are decoded normally. The
            // material therefore sees the loop point immediately instead of
            // waiting out the keyframe seek.
            if (needSeek && looping && v.loopCacheValid) {
                const int64_t tolerance = 2 * std::max<int64_t>(1, frameTicks(v));
                if (v.loopCachePts - target <= tolerance && target - v.loopCachePts <= tolerance) {
                    int cacheSlot = -1;
                    if (tryAcquireSlot(v, cacheSlot) && v.slots[cacheSlot].mappedData) {
                        std::memcpy(v.slots[cacheSlot].mappedData, v.loopCache.data(),
                                    static_cast<size_t>(v.packedBytes));
                        std::lock_guard<std::mutex> g(v.mutex);
                        v.publishedQueue.push_back({cacheSlot, v.loopCachePts});
                        ++v.st.loopCacheHits;
                        published = true;
                    } else if (cacheSlot >= 0) {
                        std::lock_guard<std::mutex> g(v.mutex);
                        v.slotInUse[cacheSlot] = false;
                        v.slotCv.notify_all();
                    }
                }
            }

            if (!needSeek) {
                // the frame the material already samples may still cover this request
                std::lock_guard<std::mutex> g(v.mutex);
                if (v.materializedPts != INT64_MIN && v.materializedPts >= target &&
                    (v.materializedPts - target) <= std::max<int64_t>(1, frameTicks(v))) {
                    ++v.st.cacheHits;
                    ++v.st.requestsServed;
                    v.st.decodePending = v.hasRequest && v.requestSeq != v.servedSeq;
                    v.workerBusy.store(false, std::memory_order_release);
                    v.slotCv.notify_all();
                    lk.lock();
                    continue;
                }
            }

            if (needSeek) {
                if (!seekTo(v, target)) {
                    std::lock_guard<std::mutex> g(v.mutex);
                    ++v.st.requestsServed;
                    v.st.decodePending = v.hasRequest && v.requestSeq != v.servedSeq;
                    v.workerBusy.store(false, std::memory_order_release);
                    v.slotCv.notify_all();
                    lk.lock();
                    continue;
                }
                // The decoder now sits on the keyframe at or before `target`, so
                // decoding forward reaches it. Recording that position keeps a
                // superseding request with a forward target from seeking again
                // (re-seeking on every supersession is what stalled the loop).
                positionPts = target;
            }

            uint64_t decoded = 0;
            if (decodeUntil(v, target, seq, true, superseded, jump, &decoded)) {
                positionPts = v.swFrame->pts;
                int slot = -1;
                if (acquireSlot(v, slot)) {
                    if (scratch.size() < static_cast<size_t>(v.packedBytes)) scratch.resize(static_cast<size_t>(v.packedBytes));
                    if (packFrame(v, v.swFrame, scratch.data()) && v.slots[slot].mappedData) {
                        const int64_t pts = v.swFrame->pts;
                        std::memcpy(v.slots[slot].mappedData, scratch.data(), static_cast<size_t>(v.packedBytes));
                        // R9: retain the first frame of a looping clip so a
                        // wrap can be served without a seek. Only the start of
                        // the clip is cached (one packed YUV frame); the cache
                        // never grows with the clip length.
                        bool cachedNow = false;
                        if (looping && pts >= v.startPts &&
                            pts - v.startPts <= 2 * std::max<int64_t>(1, frameTicks(v)) &&
                            (!v.loopCacheValid || pts < v.loopCachePts)) {
                            if (v.loopCache.size() < static_cast<size_t>(v.packedBytes))
                                v.loopCache.resize(static_cast<size_t>(v.packedBytes));
                            std::memcpy(v.loopCache.data(), scratch.data(), static_cast<size_t>(v.packedBytes));
                            v.loopCachePts = pts;
                            v.loopCacheValid = true;
                            cachedNow = true;
                        }
                        std::lock_guard<std::mutex> g(v.mutex);
                        v.publishedQueue.push_back({slot, pts});
                        if (cachedNow) v.st.loopCacheBytes = static_cast<uint64_t>(v.packedBytes);
                        published = true;
                    } else {
                        std::lock_guard<std::mutex> g(v.mutex);
                        v.slotInUse[slot] = false;
                        v.slotCv.notify_all();
                    }
                } else {
                    std::lock_guard<std::mutex> g(v.mutex);
                    ++v.st.requestsSuperseded;
                }
                av_frame_unref(v.swFrame);
            } else if (superseded) {
                std::lock_guard<std::mutex> g(v.mutex);
                ++v.st.requestsSuperseded;
            }

            {
                std::lock_guard<std::mutex> g(v.mutex);
                v.st.framesDecoded += decoded;
                ++v.st.requestsServed;
                if (published) {
                    const double ms = nowMs() - requestStart;
                    if (needSeek) {
                        v.seekMsSum += ms;
                        ++v.seekMsCount;
                    } else {
                        v.decodeMsSum += ms;
                        ++v.decodeMsCount;
                    }
                }
                v.st.decodePending = v.hasRequest && v.requestSeq != v.servedSeq;
                v.workerBusy.store(false, std::memory_order_release);
                v.slotCv.notify_all();
            }
            lk.lock();
        }
        v.workerBusy.store(false, std::memory_order_release);
        v.slotCv.notify_all();
        lk.unlock();
    }

    void startWorker(Video& v) {
        if (v.started || !alive) return;
        v.started = true;
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            v.requestPts = 0;
            v.forceSeek = true;
            // Off-screen clips are not decoded at all (R7): the first request
            // is issued when the clip becomes visible again.
            if (visible) {
                ++v.requestSeq;
                v.hasRequest = true;
            }
        }
        v.worker = std::thread([this, &v]() { workerLoop(&v); });
        if (visible) v.requestCv.notify_one();
    }

    // ── GPU resources ─────────────────────────────────────────────────────
    bool createPipeline() {
        VkDescriptorSetLayoutBinding bindings[3] = {};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[1].descriptorCount = 1;
        bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[2].binding = 2;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[2].descriptorCount = 1;
        bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

        descLayout = app->createDescriptorSetLayout(
            bindings, 3, 0, nullptr, "VideoTextureService: descLayout");
        if (descLayout == VK_NULL_HANDLE) {
            warn("failed to create compute descriptor set layout");
            return false;
        }

        VkPushConstantRange range{};
        range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        range.offset = 0;
        range.size = sizeof(VideoConvertPushConstants);
        pipelineLayout = app->createPipelineLayout(
            &descLayout, 1, &range, 1, 0, "VideoTextureService: pipelineLayout");
        if (pipelineLayout == VK_NULL_HANDLE) {
            warn("failed to create compute pipeline layout");
            return false;
        }

        VkShaderModule module = app->getOrCreateShaderModule("shaders/computation/video/VideoYuvToRgba.comp.spv");
        if (module == VK_NULL_HANDLE) {
            warn("compute shader shaders/computation/video/VideoYuvToRgba.comp.spv missing (run `make shaders`)");
            return false;
        }
        VkPipelineShaderStageCreateInfo stage{};
        stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        stage.module = module;
        stage.pName = "main";
        pipeline = app->createComputePipeline(
            stage, pipelineLayout, 0, "VideoTextureService: pipeline");
        if (pipeline == VK_NULL_HANDLE) {
            warn("failed to create compute pipeline");
            return false;
        }

        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_NEAREST;
        samplerInfo.minFilter = VK_FILTER_NEAREST;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.maxLod = 1.0f;
        if (vkCreateSampler(app->getDevice(), &samplerInfo, nullptr, &sampler) != VK_SUCCESS) {
            warn("failed to create sampler");
            return false;
        }
        app->resources.addSampler(sampler, "VideoTextureService: sampler");

        VkDescriptorPoolSize poolSizes[2] = {};
        poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        poolSizes[0].descriptorCount = 256;
        poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        poolSizes[1].descriptorCount = 512;
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        // The per-video ring descriptor sets are only (re)written while the
        // device is idle (registration, array rebuild), so no update-after-bind
        // features are needed here. A clip allocates kRing sets and unload
        // retires them without freeing (the Video object stays alive for
        // deferred callbacks), so the pool leaves headroom for reload cycles.
        poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        poolInfo.maxSets = 256;
        poolInfo.poolSizeCount = 2;
        poolInfo.pPoolSizes = poolSizes;
        if (vkCreateDescriptorPool(app->getDevice(), &poolInfo, nullptr, &descPool) != VK_SUCCESS) {
            warn("failed to create descriptor pool");
            return false;
        }
        app->resources.addDescriptorPool(descPool, "VideoTextureService: descriptorPool");
        return true;
    }

    bool writeDescriptors(Video& v, uint32_t ring) {
        if (ring >= kRing || v.descSets[ring] == VK_NULL_HANDLE || v.yuvView == VK_NULL_HANDLE) return false;
        if (v.slot >= slotCount) return false;
        const uint32_t layer = v.slot * kRing + ring;
        const VkImageView target = slotStorageViews[layer];
        if (target == VK_NULL_HANDLE) return false;

        VkDescriptorImageInfo yuvInfo{};
        yuvInfo.sampler = sampler;
        yuvInfo.imageView = v.yuvView;
        yuvInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo targetInfo{};
        targetInfo.imageView = target;
        targetInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        VkDescriptorImageInfo derivedInfo{};
        derivedInfo.imageView = derivedStorageViews[layer];
        derivedInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

        VkWriteDescriptorSet writes[3] = {};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = v.descSets[ring];
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[0].pImageInfo = &yuvInfo;
        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = v.descSets[ring];
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[1].pImageInfo = &targetInfo;
        writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[2].dstSet = v.descSets[ring];
        writes[2].dstBinding = 2;
        writes[2].descriptorCount = 1;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[2].pImageInfo = &derivedInfo;
        vkUpdateDescriptorSets(app->getDevice(), 3, writes, 0, nullptr);
        return true;
    }

    bool createVideoResources(Video& v, uint32_t slot) {
        v.slot = slot;
        v.st.slot = slot;

        // Packed YUV image: one R8 image, luma rows then interleaved chroma rows.
        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = VK_FORMAT_R8_UNORM;
        imageInfo.extent = {static_cast<uint32_t>(v.width), static_cast<uint32_t>(v.height + v.chromaHeight), 1};
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        app->createImageWithVma(imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, v.yuvImage, v.yuvAlloc, memory,
                                "VideoTextureService: packed YUV frame");
        if (v.yuvImage == VK_NULL_HANDLE) return false;
        v.yuvBytes = static_cast<uint64_t>(v.width) * static_cast<uint64_t>(v.height + v.chromaHeight);

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = v.yuvImage;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_R8_UNORM;
        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &v.yuvView) != VK_SUCCESS) return false;
        app->resources.addImageView(v.yuvView, "VideoTextureService: yuv view");

        // Host-visible staging slots (persistently mapped, reused every frame).
        v.stagingBytes = 0;
        for (int i = 0; i < kSlots; ++i) {
            v.slots[i] = app->createBuffer(static_cast<VkDeviceSize>(v.packedBytes),
                                           VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                           false);
            if (v.slots[i].buffer == VK_NULL_HANDLE) return false;
            v.stagingBytes += static_cast<uint64_t>(v.packedBytes);
        }
        v.st.gpuYuvBytes = v.yuvBytes;
        v.st.stagingBytes = v.stagingBytes;

        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = descPool;
        allocInfo.descriptorSetCount = kRing;
        VkDescriptorSetLayout setLayouts[kRing];
        for (uint32_t ring = 0; ring < kRing; ++ring) setLayouts[ring] = descLayout;
        allocInfo.pSetLayouts = setLayouts;
        if (vkAllocateDescriptorSets(app->getDevice(), &allocInfo, v.descSets.data()) != VK_SUCCESS) return false;
        for (uint32_t ring = 0; ring < kRing; ++ring) {
            app->resources.addDescriptorSet(v.descSets[ring], "VideoTextureService: per-video ring set");
            if (!writeDescriptors(v, ring)) return false;
        }
        v.currentRing.store(0, std::memory_order_relaxed);
        return true;
    }

    // Record and submit one frame: staging -> packed YUV image -> compute
    // conversion into one physical layer of the clip's upload ring (+ mip
    // chain), on the graphics queue. The frame keeps sampling the previously
    // published layer, so the upload never overwrites a layer a frame can be
    // reading:
    //  * the target ring layer is the next one that is neither the published
    //    layer nor busy with an upload (at most two uploads in flight);
    //  * the submit waits on the newest frame timeline value recorded in
    //    update(). Uploads are submitted on the graphics queue after the
    //    current frame, so queue order already guarantees that wait; it is the
    //    documented read-before-write and covers every layer, including the
    //    cases where publication lag keeps one layer current for several
    //    frames (an older history value would not bound which frames sampled
    //    it);
    //  * the upload signals the persistent upload timeline instead of a fresh
    //    binary semaphore. Nothing waits on it until the deferred fence
    //    callback records the completion; updateVideo() then registers the
    //    timeline wait for the exact value with the next frame submit and
    //    publishes the layer (write-before-read). The frame that samples the
    //    new layer therefore waits on its upload, but frames in between never
    //    do, which removes the per-upload frame serialization.
    // `stageSlot` is the host-visible staging buffer index of this clip. The
    // deferred callback captures the clip id (R10) so a load/unload between
    // submit and retirement can never release another clip's staging slot.
    VkFence submitUpload(Video& v, int stageSlot, int64_t pts) {
        // A fence callback can retire between updateVideo()'s publication pass
        // and this call (worker-thread pumps). Publish it now so the ring
        // selection below cannot overwrite the layer the next frame will sample.
        publishCompleted(v);
        const uint32_t mips = std::max(1u, videoMips);
        VideoConvertPushConstants pc = v.pc;
        pc.dstWidth = static_cast<int32_t>(videoWidth);
        pc.dstHeight = static_cast<int32_t>(videoHeight);
        const int32_t dstW = pc.dstWidth;
        const int32_t dstH = pc.dstHeight;
        const uint64_t videoId = v.id;

        // Pick the next free ring layer and reserve it. Starting one past the
        // published layer keeps uploads away from the layer frames sample;
        // ringBusy keeps them away from each other. A completed-but-unpublished
        // layer (`completedRing` newer than `publishedValue`) is the one the
        // next updateVideo() will publish, so it is reserved too: a worker-thread
        // pump can retire the fence callback between publication and this call,
        // and overwriting that layer would let the next frame sample a write.
        uint32_t ring = kRing;
        uint64_t uploadValue = 0;
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            const uint32_t current = v.currentRing.load(std::memory_order_relaxed);
            const bool hasUnpublished = v.completedValue > v.publishedValue;
            for (uint32_t candidate = 0; candidate < kRing; ++candidate) {
                const uint32_t r = (current + 1 + candidate) % kRing;
                if (v.ringBusy[r]) continue;
                if (hasUnpublished && r == v.completedRing) continue;
                ring = r;
                break;
            }
            if (ring < kRing) {
                v.ringBusy[ring] = true;
                uploadValue = nextUploadValue++;
            }
        }
        auto releaseFailed = [&]() {
            std::lock_guard<std::mutex> lk(v.mutex);
            if (ring < kRing) v.ringBusy[ring] = false;
            v.slotInUse[stageSlot] = false;
            v.uploadsInFlight = std::max(0, v.uploadsInFlight - 1);
            v.slotCv.notify_all();
        };
        if (ring >= kRing) {
            // Only possible if a fence callback never ran (device loss) or a
            // caller bypassed the uploadsInFlight cap: drop this frame rather
            // than overwrite a layer that may still be in use.
            warn("no free video ring layer for " + v.path);
            releaseFailed();
            return VK_NULL_HANDLE;
        }
        const uint32_t layer = v.slot * kRing + ring;

        const double t0 = nowMs();
        VkCommandBuffer cmd = app->allocatePrimaryCommandBuffer();
        if (cmd == VK_NULL_HANDLE) {
            warn("no command buffer for a video upload");
            releaseFailed();
            return VK_NULL_HANDLE;
        }
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS) {
            warn("vkBeginCommandBuffer failed for a video upload");
            releaseFailed();
            return VK_NULL_HANDLE;
        }

        // packed YUV image: staging -> device local
        app->recordTransitionImageLayoutLayer(cmd, v.yuvImage, VK_FORMAT_R8_UNORM, v.yuvLayout,
                                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, 0, 1);
        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {static_cast<uint32_t>(v.width), static_cast<uint32_t>(v.height + v.chromaHeight), 1};
        vkCmdCopyBufferToImage(cmd, v.slots[stageSlot].buffer, v.yuvImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        v.yuvLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        app->recordTransitionImageLayoutLayer(cmd, v.yuvImage, VK_FORMAT_R8_UNORM,
                                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);

        // video array layer: base level SHADER_READ_ONLY -> GENERAL, dispatch,
        // then rebuild the mip chain from the freshly written base level.
        // R1 timing: the conversion covers the dispatch plus the transitions
        // that make the layer sampleable; the mip chain is measured separately.
        const double convertStart = nowMs();
        app->recordTransitionImageLayoutLayer(cmd, videoArray.image, VK_FORMAT_R8G8B8A8_UNORM,
                                              slotLayouts[layer], VK_IMAGE_LAYOUT_GENERAL, 1, layer, 1);
        app->recordTransitionImageLayoutLayer(cmd, derivedArray.image, VK_FORMAT_R8_UNORM,
                                              derivedLayouts[layer], VK_IMAGE_LAYOUT_GENERAL, 1, layer, 1);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &v.descSets[ring], 0, nullptr);
        vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, (static_cast<uint32_t>(dstW) + 15) / 16, (static_cast<uint32_t>(dstH) + 15) / 16, 1);
        app->recordTransitionImageLayoutLayer(cmd, derivedArray.image, VK_FORMAT_R8_UNORM,
                                              VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                              1, layer, 1);
        app->recordTransitionImageLayoutLayer(cmd, videoArray.image, VK_FORMAT_R8G8B8A8_UNORM,
                                              VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                              1, layer, 1);
        const double convertMs = nowMs() - convertStart;

        const double mipStart = nowMs();
        app->recordGenerateMipmaps(cmd, videoArray.image, VK_FORMAT_R8G8B8A8_UNORM,
                                   static_cast<int32_t>(videoWidth), static_cast<int32_t>(videoHeight),
                                   mips, 1, layer);
        const double mipMs = nowMs() - mipStart;
        slotLayouts[layer] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        derivedLayouts[layer] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        std::vector<VkSemaphore> waits;
        std::vector<uint64_t> waitValues;
        const VkSemaphore timeline = app->getFrameTimelineSemaphore();
        if (timeline != VK_NULL_HANDLE) {
            waits.push_back(timeline);
            waitValues.push_back(frameWaitValue());
        }
        VkSemaphore timelineSignal = uploadTimeline;
        const double submitStart = nowMs();
        VkFence fence = app->submitCommandBufferAsyncToQueue(cmd, app->getGraphicsQueue(), &timelineSignal, waits,
                                                             false, {}, waitValues, uploadValue);
        const double submitMs = nowMs() - submitStart;
        if (fence == VK_NULL_HANDLE) {
            warn("video upload submit failed for " + v.path);
            releaseFailed();
            return VK_NULL_HANDLE;
        }
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            v.materializedPts = pts;
            v.st.frameTime = ptsToSeconds(v, pts);
            v.st.lastUploadMs = nowMs() - t0;
            ++v.st.framesSubmitted;
            v.convertMsSum += convertMs;
            v.mipMsSum += mipMs;
            v.submitMsSum += submitMs;
            ++v.uploadMsCount;
        }
        // The staging slot and the ring layer are released once the GPU
        // consumed the upload. The callback resolves the clip by id (not by
        // vector position), records upload completion + fence latency and
        // stores the completed ring layer; updateVideo() publishes it after
        // registering the upload-timeline wait, so the sampled layer is never
        // newer than its dependency. The layer layouts are already tracked at
        // record time above, so a clip that unloaded and had its slot reused is
        // never touched here.
        const double submitTimestamp = submitStart;
        std::weak_ptr<Impl> weak = weak_from_this();
        app->deferDestroyUntilFence(fence, [weak, videoId, stageSlot, ring, uploadValue, submitTimestamp]() {
            auto impl = weak.lock();
            if (!impl || !impl->alive) return;
            Video* vp = impl->findVideo(videoId);
            if (!vp) return;  // clip retired and its uploads drained, or unloaded
            const double latencyMs = nowMs() - submitTimestamp;
            {
                std::lock_guard<std::mutex> lk(vp->mutex);
                if (stageSlot >= 0 && stageSlot < kSlots) vp->slotInUse[stageSlot] = false;
                vp->uploadsInFlight = std::max(0, vp->uploadsInFlight - 1);
                ++vp->st.framesUploaded;
                vp->uploadLatencyMsSum += latencyMs;
                if (ring < kRing) {
                    vp->ringBusy[ring] = false;
                    if (uploadValue > vp->completedValue) {
                        vp->completedValue = uploadValue;
                        vp->completedRing = ring;
                    }
                }
            }
            vp->slotCv.notify_all();
        });
        return fence;
    }

    // The newest frame timeline value recorded by update() (main thread).
    // submitUpload waits on it before writing a ring layer.
    uint64_t frameWaitValue() const {
        if (frameTimelineCount == 0) return app ? app->getFrameTimelineValue() : 0;
        const uint32_t last = (frameTimelineCursor + kRing - 1) % kRing;
        return frameTimelineHistory[last];
    }

    // Publish the newest completed upload of one clip (main thread, called at
    // the start of updateVideo). The upload fence has already signaled, so the
    // timeline wait is satisfied; registering it before storing currentRing
    // guarantees the next frame submit waits on the upload of the exact layer
    // it samples. Publication is delayed to this main-thread point instead of
    // the deferred callback so no frame can observe the layer between its
    // completion and the registration of its dependency.
    void publishCompleted(Video& v) {
        uint32_t ring = 0;
        uint64_t value = 0;
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            if (v.completedValue <= v.publishedValue) return;
            ring = v.completedRing;
            value = v.completedValue;
        }
        if (uploadTimeline == VK_NULL_HANDLE) return;  // shutdown: keep it unpublished
        if (v.slot >= slotCount || ring >= kRing) return;
        app->addCompositeTimelineWait(uploadTimeline, value);
        // Advance the clip's own ring cursor (used by submitUpload to pick the
        // next free layer) together with the sampled layer seen by consumers.
        v.currentRing.store(ring, std::memory_order_release);
        slotCurrentRing[v.slot].store(ring, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            v.publishedValue = value;
        }
    }

    // Decode the software frame at or after targetPts into packed NV12/YUV
    // bytes for deterministic offline playback. Uses an isolated single-thread
    // decoder so async worker state cannot affect the result.
    bool decodeFrameAtSoftware(const Video& v, int64_t targetPts,
                               int64_t& outPts, std::vector<uint8_t>& packed) const {
        AVFormatContext* fmt = nullptr;
        AVCodecContext* dec = nullptr;
        AVPacket* pkt = av_packet_alloc();
        AVFrame* frame = av_frame_alloc();
        AVFrame* best = av_frame_alloc();
        AVFrame* converted = av_frame_alloc();
        SwsContext* sws = nullptr;
        auto cleanup = [&]() {
            if (sws) sws_freeContext(sws);
            if (converted) av_frame_free(&converted);
            if (best) av_frame_free(&best);
            if (frame) av_frame_free(&frame);
            if (pkt) av_packet_free(&pkt);
            if (dec) avcodec_free_context(&dec);
            if (fmt) avformat_close_input(&fmt);
        };
        if (!pkt || !frame || !best || !converted) { cleanup(); return false; }
        if (avformat_open_input(&fmt, v.path.c_str(), nullptr, nullptr) < 0 ||
            avformat_find_stream_info(fmt, nullptr) < 0) {
            cleanup();
            return false;
        }
        const int streamIndex = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (streamIndex < 0) { cleanup(); return false; }
        const AVStream* stream = fmt->streams[streamIndex];
        const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!codec) { cleanup(); return false; }
        dec = avcodec_alloc_context3(codec);
        if (!dec || avcodec_parameters_to_context(dec, stream->codecpar) < 0 ||
            avcodec_open2(dec, codec, nullptr) < 0) {
            cleanup();
            return false;
        }
        dec->thread_count = 1;
        if (av_seek_frame(fmt, streamIndex, targetPts, AVSEEK_FLAG_BACKWARD) < 0)
            av_seek_frame(fmt, streamIndex, 0, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(dec);
        int64_t fallbackPts = 0;
        int64_t bestPts = INT64_MIN;
        bool flushSent = false;
        bool eof = false;
        while (!eof) {
            int rc = avcodec_receive_frame(dec, frame);
            if (rc == 0) {
                int64_t pts = frame->best_effort_timestamp;
                if (pts == AV_NOPTS_VALUE) {
                    fallbackPts += frameTicks(v);
                    pts = fallbackPts;
                } else {
                    fallbackPts = pts;
                }
                av_frame_unref(best);
                av_frame_move_ref(best, frame);
                bestPts = pts;
                if (pts >= targetPts) break;
                continue;
            }
            if (rc == AVERROR(EAGAIN)) {
                if (flushSent) { eof = true; break; }
                const int read = av_read_frame(fmt, pkt);
                if (read < 0) {
                    avcodec_send_packet(dec, nullptr);
                    flushSent = true;
                    continue;
                }
                if (pkt->stream_index == streamIndex) {
                    const int sent = avcodec_send_packet(dec, pkt);
                    av_packet_unref(pkt);
                    if (sent < 0 && sent != AVERROR(EAGAIN)) { cleanup(); return false; }
                } else {
                    av_packet_unref(pkt);
                }
                continue;
            }
            if (rc == AVERROR_EOF) break;
            cleanup();
            return false;
        }
        if (best->data[0] == nullptr || best->width != v.width ||
            best->height != v.height) {
            cleanup();
            return false;
        }
        const AVFrame* src = best;
        if (best->format != AV_PIX_FMT_YUV420P && best->format != AV_PIX_FMT_NV12) {
            sws = sws_getContext(best->width, best->height,
                                 static_cast<AVPixelFormat>(best->format),
                                 best->width, best->height, AV_PIX_FMT_YUV420P,
                                 SWS_BILINEAR, nullptr, nullptr, nullptr);
            if (!sws) { cleanup(); return false; }
            converted->format = AV_PIX_FMT_YUV420P;
            converted->width = best->width;
            converted->height = best->height;
            if (av_frame_get_buffer(converted, 32) < 0) { cleanup(); return false; }
            sws_scale(sws, best->data, best->linesize, 0, best->height,
                      converted->data, converted->linesize);
            src = converted;
        }
        packed.resize(static_cast<size_t>(v.packedBytes));
        if (!packFrame(v, src, packed.data())) { cleanup(); return false; }
        outPts = bestPts;
        cleanup();
        return true;
    }

    // Synchronous deterministic per-frame pump: advance each clip's clock with
    // the fixed animation dt, decode the target frame, upload it, wait for the
    // upload fence and publish the resulting ring layer before frame recording.
    void updateDeterministic(float dt) {
        if (!initialized) return;
        // Drain callbacks for any uploads submitted before deterministic mode
        // (the beginDeterministicPlayback() handoff already drained the worker
        // uploads; this only retires completed deferred callbacks).
        if (app) app->processPendingCommandBuffers();
        for (auto& vp : videos) {
            if (!vp) continue;
            Video& v = *vp;
            {
                std::lock_guard<std::mutex> lk(v.mutex);
                v.secondsSinceLoad += static_cast<double>(dt);
                if (v.st.playing) {
                    v.st.clock += static_cast<double>(dt) * v.st.rate;
                    const double duration = v.st.duration;
                    if (duration > 0.0) {
                        if (v.st.clock >= duration) {
                            if (v.st.looping) {
                                v.st.clock = std::fmod(v.st.clock, duration);
                                v.forceSeek = true;
                            } else {
                                v.st.clock = duration;
                                v.st.playing = false;
                            }
                        } else if (v.st.clock < 0.0) {
                            if (v.st.looping) {
                                v.st.clock = std::fmod(v.st.clock, duration) + duration;
                                v.forceSeek = true;
                            } else {
                                v.st.clock = 0.0;
                                v.st.playing = false;
                            }
                        }
                    }
                }
            }
            if (!visible) continue;
            int64_t desired = 0;
            bool needDecode = false;
            bool skipUpload = false;
            {
                std::lock_guard<std::mutex> lk(v.mutex);
                desired = secondsToPts(v, v.st.clock);
                needDecode = (v.materializedPts == INT64_MIN) ||
                             (desired != v.detLastRequestedPts) || v.forceSeek;
                skipUpload = !needDecode;
            }
            if (skipUpload) continue;
            std::vector<uint8_t> packed;
            int64_t actualPts = desired;
            if (!decodeFrameAtSoftware(v, desired, actualPts, packed)) {
                warn("deterministic decode failed for " + v.path);
                continue;
            }
            {
                std::lock_guard<std::mutex> lk(v.mutex);
                v.detLastRequestedPts = desired;
                v.forceSeek = false;
                ++v.st.framesDecoded;
                if (v.materializedPts == actualPts) {
                    continue;
                }
            }
            int stageSlot = -1;
            {
                std::lock_guard<std::mutex> lk(v.mutex);
                for (int i = 0; i < kSlots; ++i) {
                    const int idx = (v.slotCursor + i) % kSlots;
                    if (!v.slotInUse[idx]) {
                        v.slotInUse[idx] = true;
                        v.slotCursor = (idx + 1) % kSlots;
                        stageSlot = idx;
                        break;
                    }
                }
                if (stageSlot >= 0) ++v.uploadsInFlight;
            }
            if (stageSlot < 0 || !v.slots[stageSlot].mappedData) {
                if (stageSlot >= 0) {
                    std::lock_guard<std::mutex> lk(v.mutex);
                    v.slotInUse[stageSlot] = false;
                    v.uploadsInFlight = std::max(0, v.uploadsInFlight - 1);
                    v.slotCv.notify_all();
                }
                continue;
            }
            std::memcpy(v.slots[stageSlot].mappedData, packed.data(), packed.size());
            VkFence fence = submitUpload(v, stageSlot, actualPts);
            if (fence == VK_NULL_HANDLE) {
                warn("deterministic video upload failed for " + v.path);
                continue;
            }
            if (app) {
                VulkanApp::waitFence(app->getDevice(), fence);
                app->processPendingCommandBuffers();
            }
            publishCompleted(v);
            {
                std::lock_guard<std::mutex> lk(v.mutex);
                v.st.decodePending = false;
            }
        }
        pumpRetired();
    }

    void updateVideo(Video& v, float dt) {
        publishCompleted(v);
        std::vector<Video::PublishedFrame> submitSlots;
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            v.secondsSinceLoad += static_cast<double>(dt);
            if (v.st.playing) {
                v.st.clock += static_cast<double>(dt) * v.st.rate;
                const double duration = v.st.duration;
                if (duration > 0.0) {
                    if (v.st.clock >= duration) {
                        if (v.st.looping) {
                            v.st.clock = std::fmod(v.st.clock, duration);
                            v.forceSeek = true;
                        } else {
                            v.st.clock = duration;
                            v.st.playing = false;
                        }
                    } else if (v.st.clock < 0.0) {
                        if (v.st.looping) {
                            v.st.clock = std::fmod(v.st.clock, duration) + duration;
                            v.forceSeek = true;
                        } else {
                            v.st.clock = 0.0;
                            v.st.playing = false;
                        }
                    }
                }
            }

            const int64_t desired = secondsToPts(v, v.st.clock);
            const int64_t halfFrame = std::max<int64_t>(1, frameTicks(v) / 2);
            const int64_t floorInterval = std::max<int64_t>(halfFrame,
                std::max<int64_t>(1, static_cast<int64_t>(
                    std::llround((1.0 / 30.0) / std::max(1e-9, av_q2d(v.timeBase))))));
            // R9 cadence: when the decoder is fully caught up (no request
            // outstanding, no frame queued, no upload in flight) a clip may be
            // requested once per native frame instead of the 30 Hz floor, so a
            // 60 fps clip is no longer halved. While the worker is behind, the
            // floor returns to bound supersession storms.
            const bool caughtUp = !v.st.decodePending && v.publishedQueue.empty() &&
                                  v.uploadsInFlight == 0;
            const int64_t requestInterval = caughtUp
                ? std::max<int64_t>(1, frameTicks(v))
                : floorInterval;
            // forceSeek marks a loop wrap/seek: request it even when the
            // materialized timestamp happens to be close to the new clock, so
            // playback restarts immediately at the loop point.
            const bool stale = v.forceSeek || (v.materializedPts == INT64_MIN) ||
                               std::llabs(desired - v.materializedPts) > requestInterval;

            if (!visible) {
                // R7: off-screen clips advance their clock but decode, queue
                // and upload nothing. Queued frames are handed back to the
                // worker so its staging pool stays available for the moment
                // the clip becomes visible again.
                while (!v.publishedQueue.empty()) {
                    releasePublished(v, v.publishedQueue.front());
                    v.publishedQueue.pop_front();
                    ++v.st.uploadsSkippedInvisible;
                }
                if (stale && std::llabs(desired - v.lastSuppressedPts) > requestInterval) {
                    v.lastSuppressedPts = desired;
                    ++v.st.uploadsSkippedInvisible;
                }
                v.slotCv.notify_all();
                v.st.decodePending = v.hasRequest && v.requestSeq != v.servedSeq;
                submitSlots.clear();
            } else {
                // R7: only the newest published frame can be sampled this
                // tick, so a backlog is dropped (staging slots returned)
                // instead of uploaded and immediately superseded on the GPU.
                bool dropped = false;
                while (v.publishedQueue.size() > 1) {
                    releasePublished(v, v.publishedQueue.front());
                    v.publishedQueue.pop_front();
                    ++v.st.uploadsCoalesced;
                    dropped = true;
                }
                if (dropped) v.slotCv.notify_all();

                if (stale) {
                    const bool pending = v.hasRequest && v.requestSeq != v.servedSeq;
                    // Do not supersede a pending request with a target it
                    // already covers: that was the request storm.
                    const bool needsNewerTarget = !pending || v.forceSeek ||
                                                  desired < v.requestPts ||
                                                  (desired - v.requestPts) > requestInterval;
                    if (!v.st.playing && !v.forceSeek) {
                        // R7: a paused clip starts no new decode work; the
                        // frame it already requested still uploads so the
                        // pause lands on the requested timestamp.
                        if (std::llabs(desired - v.lastSuppressedPts) > requestInterval) {
                            v.lastSuppressedPts = desired;
                            ++v.st.uploadsSkippedPaused;
                        }
                    } else if (needsNewerTarget && v.publishedQueue.size() < 2) {
                        // A clock-driven request supersedes whatever the
                        // worker is decoding (it finishes the frame in flight
                        // and then adopts the newest target, see decodeUntil),
                        // so the material tracks the current clock. Keep a
                        // small published queue so decode/pack can overlap
                        // more than one upload round-trip; uploadsInFlight
                        // bounds the GPU work while leaving free staging slots
                        // for the worker.
                        v.requestPts = desired;
                        ++v.requestSeq;
                        v.hasRequest = true;
                        v.lastSuppressedPts = INT64_MIN;
                        v.st.decodePending = true;
                        v.requestCv.notify_one();
                    }
                }
                submitSlots.clear();
                // Coalescing leaves at most one queued frame; submitting it
                // only (never a batch) keeps one upload per frame and leaves
                // staging slots for the decoder.
                while (!v.publishedQueue.empty() && v.uploadsInFlight < 2) {
                    submitSlots.push_back(v.publishedQueue.front());
                    v.publishedQueue.pop_front();
                    ++v.uploadsInFlight;
                }
            }
        }
        for (const auto& frame : submitSlots) submitUpload(v, frame.slot, frame.pts);
    }
};

#else  // !HAVE_FFMPEG

struct VideoTextureService::Impl {
    bool alive = false;
};

#endif  // HAVE_FFMPEG

// ── public API ────────────────────────────────────────────────────────────
VideoTextureService::VideoTextureService() : impl_(std::make_shared<Impl>()) {}

VideoTextureService::~VideoTextureService() { shutdown(); }

bool VideoTextureService::isVideoFile(const std::string& path) {
    const std::string ext = lowerExtension(path);
    return ext == ".mp4" || ext == ".mov" || ext == ".mkv" || ext == ".webm" || ext == ".m4v" || ext == ".avi";
}

std::vector<std::string> VideoTextureService::listVideoFiles(const std::string& directory) {
    std::vector<std::string> files;
    std::error_code ec;
    if (directory.empty() || !std::filesystem::is_directory(directory, ec)) return files;
    for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
        if (!entry.is_regular_file()) continue;
        const std::string path = entry.path().string();
        if (isVideoFile(path)) files.push_back(path);
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::vector<VideoTextureService::AvailableVideo> VideoTextureService::listAvailableVideos() {
    std::vector<AvailableVideo> result;

    // The working directory is bin/: assets/videos/<category> there holds the clips
    // staged by the build (converted by scripts/convert_videos.sh), while
    // ../assets/videos/<category> holds the converted clips committed in the
    // repository. Scanning the staged folder first (and deduplicating by name)
    // prefers the copy next to the executable; both folders carry the
    // base/extra category directly from their name. Raw masters in
    // assets/videos/raw/ are intentionally never scanned.
    std::unordered_set<std::string> seen;
    auto scan = [&](const char* dir, const char* category) {
        for (const std::string& file : listVideoFiles(dir)) {
            AvailableVideo clip;
            clip.name = std::filesystem::path(file).stem().string();
            if (!seen.insert(clip.name).second) continue;
            clip.category = category;
            clip.path = file;
            result.push_back(std::move(clip));
        }
    };
    // Post-assets/ layout: staged copies live under bin/assets/videos/<category>,
    // repository copies under ../assets/videos/<category> when CWD is bin/.
    constexpr const char* kStagedBase = "assets/videos/base";
    constexpr const char* kSourceBase = "../assets/videos/base";
    constexpr const char* kStagedExtra = "assets/videos/extra";
    constexpr const char* kSourceExtra = "../assets/videos/extra";
    scan(kStagedBase, "base");
    scan(kSourceBase, "base");
    scan(kStagedExtra, "extra");
    scan(kSourceExtra, "extra");

    // base first, then name
    std::sort(result.begin(), result.end(), [](const AvailableVideo& a, const AvailableVideo& b) {
        if (a.category != b.category) return a.category == "base";
        return a.name < b.name;
    });
    return result;
}

#ifdef HAVE_FFMPEG

bool VideoTextureService::initialize(VulkanApp* app, TextureArrayManager* arrays, uint32_t slotCount) {
    Impl& impl = *impl_;
    if (!app || !arrays) {
        std::cerr << "[VideoTextureService] initialize needs a VulkanApp and a TextureArrayManager\n";
        return false;
    }
    if (impl.initialized) return true;
    impl.app = app;
    impl.arrays = arrays;
    if (const char* slots = std::getenv("VULKAN_VIDEO_SLOTS")) {
        const int requested = std::atoi(slots);
        if (requested > 0) slotCount = static_cast<uint32_t>(requested);
    }
    impl.slotCount = std::clamp(slotCount, 1u, Impl::kMaxSlots);
    impl.backendPreference = envString("VULKAN_VIDEO_BACKEND");
    if (impl.backendPreference.empty()) impl.backendPreference = "auto";
    impl.debugLog = envFlag("VULKAN_VIDEO_DEBUG");
    impl.benchPending = envFlag("VULKAN_VIDEO_BENCH");
    impl.probeBackend();
    std::cout << "[VideoTextureService] ffmpeg " << av_version_info() << std::endl;

    if (!impl.createPipeline()) return false;
    // Persistent upload timeline (R8): one signal per upload, one wait per
    // publication when the next frame samples the new layer.
    impl.uploadTimeline = app->createTimelineSemaphore(0);
    for (uint32_t slot = 0; slot < Impl::kMaxSlots; ++slot)
        impl.slotCurrentRing[slot].store(0, std::memory_order_relaxed);
    // The video array is dedicated to clips and sized like the material arrays
    // (same texel density as a normal material layer), with slotCount logical
    // slots of kLayerRing physical layers.
    if (!impl.createVideoArray(arrays->width, arrays->height)) {
        std::cerr << "[VideoTextureService] failed to create the video texture array\n";
        return false;
    }
    std::cout << "[VideoTextureService] video array: " << impl.slotCount << " slots x "
              << Impl::kRing << " upload-ring layers at "
              << impl.videoWidth << "x" << impl.videoHeight << " (" << impl.videoMips << " mips, "
              << (static_cast<uint64_t>(impl.videoWidth) * impl.videoHeight * 4ull * 4ull / 3ull * impl.slotCount * Impl::kRing / (1024 * 1024))
              << " MiB albedo, "
              << (static_cast<uint64_t>(impl.videoWidth) * impl.videoHeight * impl.slotCount * Impl::kRing / (1024 * 1024))
              << " MiB R8 roughness)" << std::endl;
    impl.initialized = true;
    return true;
}

int VideoTextureService::loadVideo(const std::string& path, const std::string& name) {
    Impl& impl = *impl_;
    if (!impl.initialized) {
        std::cerr << "[VideoTextureService] loadVideo before initialize\n";
        return -1;
    }
    // First free slot (clips are rarely unloaded, so a linear scan is fine).
    uint32_t slot = impl.slotCount;
    for (uint32_t candidate = 0; candidate < impl.slotCount; ++candidate) {
        bool used = false;
        for (const auto& video : impl.videos) {
            if (video && video->slot == candidate) { used = true; break; }
        }
        if (!used) { slot = candidate; break; }
    }
    if (slot >= impl.slotCount) {
        std::cerr << "[VideoTextureService] video array full (" << impl.slotCount
                  << " slots, VULKAN_VIDEO_SLOTS); cannot load " << path << "\n";
        return -1;
    }

    auto video = std::make_unique<Video>();
    video->path = path;
    video->st.name = name.empty() ? std::filesystem::path(path).stem().string() : name;
    video->st.path = path;
    // Clips always start playing and looping. Pausing is an explicit action in
    // the Video Textures widget (Play/Pause controls); no startup switch can
    // leave a material on a frozen frame.
    video->st.playing = true;
    video->st.looping = true;
    video->st.rate = 1.0f;

    if (!impl.openDecoder(*video)) return -1;
    impl.primeSlot(slot);
    if (!impl.createVideoResources(*video, slot)) {
        std::cerr << "[VideoTextureService] GPU resources failed for " << path << "\n";
        return -1;
    }

    std::cout << "[VideoTexture] +" << video->st.name << " -> video slot " << slot
              << " (" << video->st.width << "x" << video->st.height << ", " << video->st.codec << ", "
              << video->st.backend << ", " << video->st.duration << "s @ " << video->st.fps << " fps, "
              << video->st.keyframeCount << " keyframes, " << (video->st.compressedBytes / (1024 * 1024))
              << " MiB compressed)\n";

    impl.registerVideo(*video);
    video->st.visible = impl.visible;
    impl.videos.push_back(std::move(video));
    if (!impl.benchPending) impl.startWorker(*impl.videos.back());
    return static_cast<int>(slot);
}

void VideoTextureService::unloadVideo(uint32_t slot) {
    Impl& impl = *impl_;
    for (size_t i = 0; i < impl.videos.size(); ++i) {
        if (!impl.videos[i] || impl.videos[i]->slot != slot) continue;
        std::unique_ptr<Video> video = std::move(impl.videos[i]);
        impl.videos.erase(impl.videos.begin() + static_cast<std::ptrdiff_t>(i));
        // Free the layer for reuse immediately; the old clip keeps its id in
        // the upload map until its in-flight uploads retired so their deferred
        // callbacks can still release the staging slots exactly once.
        impl.slotOwner[slot] = 0;
        {
            std::lock_guard<std::mutex> lk(video->mutex);
            video->quit = true;
        }
        video->requestCv.notify_all();
        video->slotCv.notify_all();
        if (video->worker.joinable()) video->worker.join();
        // R10: never clear the layer while one of the clip's uploads may still
        // write it. The clear (and the upload-map erasure) is deferred to the
        // retire pump once uploadsInFlight reaches zero; if a new clip already
        // claimed the layer, that clip owns (and primed) it and the deferred
        // clear is skipped.
        bool busy = false;
        {
            std::lock_guard<std::mutex> lk(video->mutex);
            busy = video->uploadsInFlight > 0;
        }
        video->primePending = true;
        impl.retired.push_back(std::move(video));
        if (!busy) impl.pumpRetired();
        std::cout << "[VideoTexture] -slot " << slot << " unloaded" << (busy ? " (layer clear deferred)" : "")
                  << "\n";
        return;
    }
}

void VideoTextureService::shutdown() {
    Impl& impl = *impl_;
    impl.alive = false;
    for (auto& video : impl.videos) {
        if (!video) continue;
        {
            std::lock_guard<std::mutex> lk(video->mutex);
            video->quit = true;
        }
        video->requestCv.notify_all();
        video->slotCv.notify_all();
        if (video->worker.joinable()) video->worker.join();
    }
    // Move the active clips into `retired` instead of destroying them: a
    // deferred upload callback may already have resolved a Video* through the
    // id map (callbacks run on worker threads), so every Video object must
    // stay alive until the Impl is destroyed. The map is cleared before the
    // move, so later callbacks find no clip and become no-ops.
    {
        std::lock_guard<std::mutex> lk(impl.idMutex);
        impl.idVideos.clear();
    }
    for (auto& video : impl.videos) {
        if (video) impl.retired.push_back(std::move(video));
    }
    impl.videos.clear();
    impl.slotOwner.fill(0);
    impl.videoArray = TextureImage{};
    impl.derivedArray = TextureImage{};
    impl.videoSampler = VK_NULL_HANDLE;
    impl.slotStorageViews.fill(VK_NULL_HANDLE);
    impl.slotPreviewViews.fill(VK_NULL_HANDLE);
    impl.slotPreviews.fill(0);
    impl.derivedStorageViews.fill(VK_NULL_HANDLE);
    impl.derivedPreviewViews.fill(VK_NULL_HANDLE);
    impl.derivedPreviews.fill(0);
    impl.slotLayouts.fill(VK_IMAGE_LAYOUT_UNDEFINED);
    impl.derivedLayouts.fill(VK_IMAGE_LAYOUT_UNDEFINED);
    for (auto& ring : impl.slotCurrentRing) ring.store(0, std::memory_order_relaxed);
    // The upload timeline itself stays registered with the app's resource
    // manager: a frame submit may already hold a wait on it (device teardown
    // destroys it with the other tracked semaphores).
    impl.uploadTimeline = VK_NULL_HANDLE;
    impl.nextUploadValue = 1;
    impl.frameTimelineCount = 0;
    impl.frameTimelineCursor = 0;
    impl.initialized = false;
}

size_t VideoTextureService::count() const { return impl_->videos.size(); }

bool VideoTextureService::empty() const { return impl_->videos.empty(); }

uint32_t VideoTextureService::slotCapacity() const { return impl_->slotCount; }

VkImageView VideoTextureService::videoArrayView() const { return impl_->videoArray.view; }
VkSampler VideoTextureService::videoArraySampler() const { return impl_->videoSampler; }
VkImageView VideoTextureService::videoDerivedArrayView() const { return impl_->derivedArray.view; }
VkSampler VideoTextureService::videoDerivedArraySampler() const { return impl_->videoSampler; }
uint32_t VideoTextureService::videoArrayWidth() const { return impl_->videoWidth; }
uint32_t VideoTextureService::sampleLayer(uint32_t slot) const {
    Impl& impl = *impl_;
    // An uninitialized service or a material pointing past the array has no
    // physical layer of its own; layer 0 is always primed and sampleable, so
    // the shader never indexes outside the array view.
    if (!impl.initialized || impl.slotCount == 0 || slot >= impl.slotCount) return 0;
    const uint32_t ring = impl.slotCurrentRing[slot].load(std::memory_order_acquire);
    return slot * Impl::kRing + (ring < Impl::kRing ? ring : 0);
}

ImTextureID VideoTextureService::previewTexture(uint32_t slot) {
    Impl& impl = *impl_;
    if (!impl.initialized || slot >= impl.slotCount) return 0;
    // Map the logical slot to the currently published physical layer so the
    // preview follows a ring wrap instead of freezing on the first layer.
    const uint32_t layer = sampleLayer(slot);
    if (impl.slotPreviews[layer]) return impl.slotPreviews[layer];
    if (impl.videoArray.image == VK_NULL_HANDLE || impl.videoSampler == VK_NULL_HANDLE) return 0;

    // Separate per-layer 2D view with the capped mip chain (the compute-target
    // storage view is mip-0 only); created on first preview use.
    if (impl.slotPreviewViews[layer] == VK_NULL_HANDLE) {
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = impl.videoArray.image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, impl.videoMips, layer, 1};
        if (vkCreateImageView(impl.app->getDevice(), &viewInfo, nullptr,
                              &impl.slotPreviewViews[layer]) != VK_SUCCESS) {
            return 0;
        }
        impl.app->resources.addImageView(impl.slotPreviewViews[layer],
                                         "VideoTextureService: preview view");
    }
    impl.slotPreviews[layer] = (ImTextureID)ImGui_ImplVulkan_AddTexture(
        impl.videoSampler, impl.slotPreviewViews[layer], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return impl.slotPreviews[layer];
}

ImTextureID VideoTextureService::derivedPreviewTexture(uint32_t slot, uint32_t map) {
    Impl& impl = *impl_;
    // The derived array stores roughness only; every map id previews the same
    // channel so cached callers (Normal/Height tabs) cannot show stale data.
    (void)map;
    if (!impl.initialized || slot >= impl.slotCount) return 0;
    const uint32_t layer = sampleLayer(slot);
    if (impl.derivedPreviews[layer]) return impl.derivedPreviews[layer];
    if (impl.derivedArray.image == VK_NULL_HANDLE || impl.videoSampler == VK_NULL_HANDLE) return 0;

    VkImageView& view = impl.derivedPreviewViews[layer];
    if (view == VK_NULL_HANDLE) {
        // R8 roughness swizzled into RGB with an opaque alpha for the panel.
        VkComponentMapping components{};
        components = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R,
                      VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ONE};

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = impl.derivedArray.image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_R8_UNORM;
        viewInfo.components = components;
        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, layer, 1};
        if (vkCreateImageView(impl.app->getDevice(), &viewInfo, nullptr, &view) != VK_SUCCESS) {
            return 0;
        }
        impl.app->resources.addImageView(view, "VideoTextureService: derived preview view");
    }
    impl.derivedPreviews[layer] = (ImTextureID)ImGui_ImplVulkan_AddTexture(
        impl.videoSampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return impl.derivedPreviews[layer];
}

void VideoTextureService::invalidatePreviews() {
    // Only drop the cached handles: the ImGui descriptor pool they came from has
    // already been (or is about to be) recreated, so RemoveTexture is not valid.
    impl_->slotPreviews.fill(0);
    impl_->derivedPreviews.fill(0);
}

VideoTextureService::VideoState VideoTextureService::state(size_t index) const {
    Impl& impl = *impl_;
    VideoState out;
    if (index >= impl.videos.size()) return out;
    Video& v = *impl.videos[index];
    std::lock_guard<std::mutex> lk(v.mutex);
    out = v.st;
    out.visible = impl.visible;
    out.layer = sampleLayer(v.slot);
    const auto average = [](double sum, uint64_t n) { return n ? sum / static_cast<double>(n) : 0.0; };
    out.avgDecodeMs = average(v.decodeMsSum, v.decodeMsCount);
    out.avgSeekMs = average(v.seekMsSum, v.seekMsCount);
    out.avgConvertMs = average(v.convertMsSum, v.uploadMsCount);
    out.avgMipMs = average(v.mipMsSum, v.uploadMsCount);
    out.avgSubmitMs = average(v.submitMsSum, v.uploadMsCount);
    out.avgUploadLatencyMs = average(v.uploadLatencyMsSum, v.st.framesUploaded);
    out.uploadsPerSecond = v.secondsSinceLoad > 0.05
                               ? static_cast<double>(v.st.framesSubmitted) / v.secondsSinceLoad
                               : 0.0;
    return out;
}

std::vector<VideoTextureService::VideoState> VideoTextureService::states() const {
    std::vector<VideoState> out;
    out.reserve(count());
    for (size_t i = 0; i < count(); ++i) out.push_back(state(i));
    return out;
}

void VideoTextureService::update(float dt) {
    Impl& impl = *impl_;
    if (!impl.initialized || impl.videos.empty()) return;
#ifdef HAVE_FFMPEG
    if (impl.deterministicMode) {
        impl.updateDeterministic(dt);
        return;
    }
#endif
    if (impl.benchPending) {
        // Benchmark mode: runBenchmark() measures on the idle decoders and then
        // starts the playback workers. If it was never called, start them here.
        impl.diagTimer += dt;
        if (impl.diagTimer > 10.0) {
            impl.benchPending = false;
            for (auto& video : impl.videos) {
                if (video) impl.startWorker(*video);
            }
        }
        return;
    }
    // One frame-timeline value per update (R8): update() runs after present,
    // so this is the value of the frame just submitted. submitUpload() waits on
    // the newest entry before writing a ring layer.
    if (impl.app) {
        impl.frameTimelineHistory[impl.frameTimelineCursor] = impl.app->getFrameTimelineValue();
        impl.frameTimelineCursor = (impl.frameTimelineCursor + 1) % Impl::kRing;
        impl.frameTimelineCount = std::min(impl.frameTimelineCount + 1, Impl::kRing);
    }
    for (size_t i = 0; i < impl.videos.size(); ++i) {
        impl.updateVideo(*impl.videos[i], dt);
    }
    impl.pumpRetired();
    impl.diagTimer += dt;
    if (impl.debugLog && impl.diagTimer >= 5.0) {
        impl.diagTimer = 0.0;
        logDiagnostics();
    }
}

void VideoTextureService::beginDeterministicPlayback() {
#ifdef HAVE_FFMPEG
    Impl& impl = *impl_;
    if (!impl.initialized || impl.deterministicMode) return;
    impl.deterministicMode = true;
    impl.detSavedVisible = impl.visible;
    impl.frameTimelineCount = 0;
    if (impl.app) {
        impl.app->deviceWaitIdle();
        impl.app->processPendingCommandBuffers();
    }
    for (auto& vp : impl.videos) {
        if (!vp) continue;
        Video& v = *vp;
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            v.currentRing.store(0, std::memory_order_release);
            v.completedRing = 0;
            v.completedValue = 0;
            v.publishedValue = 0;
            for (bool& busy : v.ringBusy) busy = false;
            if (v.slot < impl.slotCount)
                impl.slotCurrentRing[v.slot].store(0, std::memory_order_release);
            v.detSavedValid = true;
            v.detSavedClock = v.st.clock;
            v.detSavedPlaying = v.st.playing;
            v.detSavedLooping = v.st.looping;
            v.detSavedRate = v.st.rate;
            v.hasRequest = false;
            ++v.requestSeq;
            v.servedSeq = v.requestSeq;
            v.st.decodePending = false;
            v.forceSeek = true;
            v.st.clock = 0.0;
            v.materializedPts = INT64_MIN;
            v.detLastRequestedPts = INT64_MIN;
            v.st.frameTime = 0.0;
            while (!v.publishedQueue.empty()) {
                Impl::releasePublished(v, v.publishedQueue.front());
                v.publishedQueue.pop_front();
            }
            for (int i = 0; i < kSlots; ++i) v.slotInUse[i] = false;
            v.slotCv.notify_all();
        }
        v.requestCv.notify_all();
        while (v.workerBusy.load(std::memory_order_acquire))
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            while (!v.publishedQueue.empty()) {
                Impl::releasePublished(v, v.publishedQueue.front());
                v.publishedQueue.pop_front();
            }
        }
    }
    if (impl.app) {
        impl.app->deviceWaitIdle();
        impl.app->processPendingCommandBuffers();
    }
#endif
}

void VideoTextureService::endDeterministicPlayback() {
#ifdef HAVE_FFMPEG
    Impl& impl = *impl_;
    if (!impl.initialized || !impl.deterministicMode) return;
    impl.deterministicMode = false;
    impl.visible = impl.detSavedVisible;
    for (auto& vp : impl.videos) {
        if (!vp) continue;
        Video& v = *vp;
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            v.st.visible = impl.visible;
            if (v.detSavedValid) {
                v.st.clock = v.detSavedClock;
                v.st.playing = v.detSavedPlaying;
                v.st.looping = v.detSavedLooping;
                v.st.rate = v.detSavedRate;
                v.detSavedValid = false;
            }
            v.materializedPts = INT64_MIN;
            v.detLastRequestedPts = INT64_MIN;
            v.forceSeek = true;
            v.st.decodePending = false;
            while (!v.publishedQueue.empty()) {
                Impl::releasePublished(v, v.publishedQueue.front());
                v.publishedQueue.pop_front();
            }
            if (impl.visible) {
                v.requestPts = impl.secondsToPts(v, v.st.clock);
                ++v.requestSeq;
                v.hasRequest = true;
                v.st.decodePending = true;
            } else {
                ++v.requestSeq;
                v.servedSeq = v.requestSeq;
                v.hasRequest = false;
            }
        }
        v.requestCv.notify_all();
        v.slotCv.notify_all();
    }
#endif
}

void VideoTextureService::setVisible(bool visible) {
    Impl& impl = *impl_;
    if (!impl.initialized || impl.visible == visible) return;
    impl.visible = visible;
#ifdef HAVE_FFMPEG
    if (impl.deterministicMode) {
        for (auto& video : impl.videos) {
            if (!video) continue;
            std::lock_guard<std::mutex> lk(video->mutex);
            video->st.visible = visible;
            while (!video->publishedQueue.empty()) {
                Impl::releasePublished(*video, video->publishedQueue.front());
                video->publishedQueue.pop_front();
            }
        }
        return;
    }
#endif
    for (auto& video : impl.videos) {
        if (!video) continue;
        Video& v = *video;
        {
            std::lock_guard<std::mutex> lk(v.mutex);
            v.st.visible = visible;
            // Frames decoded while the previous state was active are stale
            // either way: when hiding they must not upload, when showing they
            // are behind the current clock. Hand their staging slots back.
            while (!v.publishedQueue.empty()) {
                Impl::releasePublished(v, v.publishedQueue.front());
                v.publishedQueue.pop_front();
                ++v.st.uploadsSkippedInvisible;
            }
            v.slotCv.notify_all();
            if (visible) {
                // Fresh request for the current clock (R7). The worker's
                // positionPts decides between a forward decode and a seek, so
                // a long off-screen period resolves with one seek instead of a
                // clock-length decode run.
                v.requestPts = impl.secondsToPts(v, v.st.clock);
                ++v.requestSeq;
                v.hasRequest = true;
                v.st.decodePending = true;
                v.requestCv.notify_one();
            } else {
                // Cancel any request that has not reached the worker yet and
                // supersede one already decoding: decodeUntil sees the newer
                // request sequence and abandons its chase, so hiding the video
                // stops decode work immediately instead of after one frame.
                ++v.requestSeq;
                v.servedSeq = v.requestSeq;
                v.hasRequest = false;
                v.st.decodePending = false;
            }
        }
    }
}

void VideoTextureService::onArraysRecreated() {
    Impl& impl = *impl_;
    if (!impl.initialized) return;
    // The video array keeps its own size across material-array rebuilds, so the
    // slots and their views stay valid: only refresh the conversion push
    // constants and rebind the per-ring descriptor sets (defensive; views are
    // unchanged).
    for (auto& video : impl.videos) {
        if (!video) continue;
        video->pc.dstWidth = static_cast<int32_t>(impl.videoWidth);
        video->pc.dstHeight = static_cast<int32_t>(impl.videoHeight);
        for (uint32_t ring = 0; ring < Impl::kRing; ++ring) impl.writeDescriptors(*video, ring);
    }
}

void VideoTextureService::setPlaying(size_t index, bool playing) {
    Impl& impl = *impl_;
    if (index >= impl.videos.size()) return;
    Video& v = *impl.videos[index];
    std::lock_guard<std::mutex> lk(v.mutex);
    v.st.playing = playing;
    if (playing) v.requestCv.notify_all();
}

void VideoTextureService::setPlayingAll(bool playing) {
    for (size_t i = 0; i < count(); ++i) setPlaying(i, playing);
}

void VideoTextureService::setLooping(size_t index, bool looping) {
    Impl& impl = *impl_;
    if (index >= impl.videos.size()) return;
    Video& v = *impl.videos[index];
    std::lock_guard<std::mutex> lk(v.mutex);
    v.st.looping = looping;
}

void VideoTextureService::setRate(size_t index, float rate) {
    Impl& impl = *impl_;
    if (index >= impl.videos.size()) return;
    Video& v = *impl.videos[index];
    std::lock_guard<std::mutex> lk(v.mutex);
    v.st.rate = std::clamp(rate, -16.0f, 16.0f);
}

void VideoTextureService::seek(size_t index, double seconds) {
    Impl& impl = *impl_;
    if (index >= impl.videos.size()) return;
    Video& v = *impl.videos[index];
    std::lock_guard<std::mutex> lk(v.mutex);
    v.st.clock = std::max(0.0, seconds);
    if (v.st.duration > 0.0) v.st.clock = std::min(v.st.clock, v.st.duration);
    v.forceSeek = true;
    for (const auto& frame : v.publishedQueue) {
        if (frame.slot >= 0) v.slotInUse[frame.slot] = false;
    }
    v.publishedQueue.clear();
    v.slotCv.notify_all();
    if (!impl.visible) {
        // Off-screen: keep the requested clock, but let setVisible(true) issue
        // the one request that settles it instead of decoding now.
        ++v.st.uploadsSkippedInvisible;
        return;
    }
    v.requestPts = impl.secondsToPts(v, v.st.clock);
    ++v.requestSeq;
    v.hasRequest = true;
    v.st.decodePending = true;
    v.requestCv.notify_all();
}

void VideoTextureService::seekAll(double seconds) {
    for (size_t i = 0; i < count(); ++i) seek(i, seconds);
}

void VideoTextureService::logDiagnostics() const {
    Impl& impl = *impl_;
    if (impl.videos.empty()) return;
    // Shared arrays: the albedo chain holds the uploaded frames (RGBA8, 4/3 of
    // the base level for the capped mip chain); the derived array is one R8
    // roughness channel per physical layer and has no mips. Both are sized for
    // slotCount logical slots × kRing physical upload-ring layers (R8).
    const uint64_t layerBytes = static_cast<uint64_t>(impl.videoWidth) * impl.videoHeight * 4ull;
    const uint64_t derivedBytes = static_cast<uint64_t>(impl.videoWidth) * impl.videoHeight *
                                  impl.slotCount * Impl::kRing;
    uint64_t compressed = 0, gpu = 0, staging = 0, naive = 0, decoded = 0, submitted = 0, uploaded = 0;
    uint64_t seeks = 0, hits = 0, loopHits = 0, coalesced = 0, skipInvisible = 0, skipPaused = 0, superseded = 0;
    for (size_t i = 0; i < impl.videos.size(); ++i) {
        const VideoState s = state(i);
        const uint64_t videoNaive = layerBytes * static_cast<uint64_t>(std::max<int64_t>(0, s.frameCount));
        compressed += static_cast<uint64_t>(std::max<int64_t>(0, s.compressedBytes));
        gpu += s.gpuYuvBytes;
        staging += s.stagingBytes;
        decoded += s.framesDecoded;
        submitted += s.framesSubmitted;
        uploaded += s.framesUploaded;
        seeks += s.seeks;
        hits += s.cacheHits;
        loopHits += s.loopCacheHits;
        coalesced += s.uploadsCoalesced;
        skipInvisible += s.uploadsSkippedInvisible;
        skipPaused += s.uploadsSkippedPaused;
        superseded += s.requestsSuperseded;
        naive += videoNaive;
        std::cout << "[VideoTexture::diag] " << s.name << " slot=" << s.slot << " layer=" << s.layer
                  << " backend=" << s.backend
                  << " codec=" << s.codec << " " << s.width << "x" << s.height << " clock=" << s.clock << "/"
                  << s.duration << " playing=" << (s.playing ? 1 : 0) << " visible=" << (s.visible ? 1 : 0)
                  << " rate=" << s.rate << " frameT=" << s.frameTime
                  << " decoded=" << s.framesDecoded << " submitted=" << s.framesSubmitted
                  << " uploaded=" << s.framesUploaded << " up/s=" << s.uploadsPerSecond
                  << " seeks=" << s.seeks << " hits=" << s.cacheHits << " loopHits=" << s.loopCacheHits
                  << " coalesced=" << s.uploadsCoalesced << " skipVis=" << s.uploadsSkippedInvisible
                  << " skipPaused=" << s.uploadsSkippedPaused << " superseded=" << s.requestsSuperseded
                  << " keyframes=" << s.keyframeCount << " avgDecode=" << s.avgDecodeMs
                  << "ms avgSeek=" << s.avgSeekMs << "ms lastUpload=" << s.lastUploadMs
                  << "ms yuv=" << (s.gpuYuvBytes / 1024) << "KiB staging=" << (s.stagingBytes / 1024)
                  << "KiB naiveRgba=" << (videoNaive / (1024 * 1024)) << "MiB" << std::endl;
        // R1 stage timings are CPU-side: recording the conversion dispatch,
        // recording the mip chain, the submit call and the latency until the
        // deferred fence callback. GPU timestamps for convert/mips/upload are
        // not measured (the profiler's `video` interval covers the render
        // pass only).
        std::cout << "[VideoTexture::diag]   stage convert=" << s.avgConvertMs << "ms mip=" << s.avgMipMs
                  << "ms submit=" << s.avgSubmitMs << "ms uploadLatency=" << s.avgUploadLatencyMs
                  << "ms (cpu/fence-callback) loopCache=" << (s.loopCacheBytes / 1024) << "KiB"
                  << std::endl;
    }
    const double ratio = naive ? (100.0 * static_cast<double>(gpu + staging) / static_cast<double>(naive)) : 0.0;
    std::cout << "[VideoTexture::diag] total videos=" << impl.videos.size() << " decoded=" << decoded
              << " submitted=" << submitted << " uploaded=" << uploaded << " seeks=" << seeks
              << " cacheHits=" << hits << " loopCacheHits=" << loopHits << " coalesced=" << coalesced
              << " skipVis=" << skipInvisible << " skipPaused=" << skipPaused
              << " superseded=" << superseded
              << " compressed=" << (compressed / (1024 * 1024)) << "MiB"
              << " gpuYuv=" << (gpu / (1024 * 1024)) << "MiB"
              << " staging=" << (staging / (1024 * 1024)) << "MiB"
              << " sharedAlbedo=" << (layerBytes * impl.slotCount * Impl::kRing * 4ull / 3ull / (1024 * 1024)) << "MiB"
              << " derivedRoughness=" << (derivedBytes / (1024 * 1024)) << "MiB"
              << " naiveRgbaAllFrames=" << (naive / (1024 * 1024)) << "MiB (" << ratio
              << "% of a fully decoded copy)" << std::endl;
}

void VideoTextureService::runBenchmark(size_t videosToTest, size_t seeksPerVideo) {
    Impl& impl = *impl_;
    if (!impl.initialized || impl.videos.empty()) {
        impl.benchPending = false;
        return;
    }
    const size_t countToTest = std::min(videosToTest, impl.videos.size());
    std::cout << "[VideoTexture::bench] measuring decode/seek behaviour (first candidate=" << impl.backendName
              << ", " << countToTest << " video(s), " << seeksPerVideo << " seek(s) each; the per-clip line "
              << "reports the confirmed backend)" << std::endl;
    for (size_t i = 0; i < countToTest; ++i) {
        Video& v = *impl.videos[i];
        bool superseded = false;
        impl.seekTo(v, 0);
        uint64_t decoded = 0;
        const uint64_t frames = static_cast<uint64_t>(std::max(1.0, 1.0 / std::max(0.01, v.frameDuration)));
        const int64_t tick = impl.frameTicks(v);
        const double t0 = nowMs();
        for (uint64_t f = 0; f < frames; ++f) {
            int64_t target = static_cast<int64_t>(f + 1) * tick;
            uint64_t seq = 0;
            if (!impl.decodeUntil(v, target, seq, false, superseded, 0, &decoded)) break;
            av_frame_unref(v.swFrame);
        }
        const double decodeMs = nowMs() - t0;
        const double fps = (decodeMs > 0.0 && decoded > 0) ? (1000.0 * static_cast<double>(decoded) / decodeMs) : 0.0;

        const int64_t span = std::max<int64_t>(1, impl.secondsToPts(v, std::max(1.0, v.st.duration - 1.0)));
        double seekMsSum = 0.0;
        size_t seekCount = 0;
        uint64_t seed = 12345u;
        for (size_t s = 0; s < seeksPerVideo && v.st.duration > 2.0; ++s) {
            seed = seed * 1103515245u + 12345u;
            const int64_t pts = static_cast<int64_t>(seed % static_cast<uint64_t>(span));
            const double start = nowMs();
            if (!impl.seekTo(v, pts)) continue;
            int64_t decodeTarget = pts;
            uint64_t seq = 0;
            if (impl.decodeUntil(v, decodeTarget, seq, false, superseded, 0)) {
                seekMsSum += nowMs() - start;
                ++seekCount;
                av_frame_unref(v.swFrame);
            }
        }

        const uint64_t layerBytes = static_cast<uint64_t>(impl.videoWidth) * impl.videoHeight * 4ull;
        const double layerMiB = static_cast<double>(layerBytes) / (1024.0 * 1024.0);
        const double naiveMiB = layerMiB * static_cast<double>(v.st.frameCount);
        const double streamingMiB = (static_cast<double>(v.st.gpuYuvBytes) + static_cast<double>(v.st.stagingBytes)) / (1024.0 * 1024.0);
        std::cout << "[VideoTexture::bench] " << v.st.name << " backend=" << v.st.backend << " codec=" << v.st.codec
                  << " sequential decode " << fps << " fps ("
                  << (fps > 0.0 ? 1000.0 / fps : 0.0) << " ms/frame), seek+decode avg="
                  << (seekCount ? seekMsSum / static_cast<double>(seekCount) : 0.0) << " ms over " << seekCount
                  << " seeks; resident per-frame bytes " << streamingMiB << " MiB vs " << naiveMiB
                  << " MiB fully decoded (" << (100.0 * streamingMiB / std::max(0.001, naiveMiB)) << "%)"
                  << " seeksCounted=" << v.st.seeks << " superseded=" << v.st.requestsSuperseded
                  << std::endl;
    }
    impl.benchPending = false;
    for (auto& video : impl.videos) {
        if (video) impl.startWorker(*video);
    }
    std::cout << "[VideoTexture::bench] done; playback workers started" << std::endl;
}

#else  // !HAVE_FFMPEG

bool VideoTextureService::initialize(VulkanApp*, TextureArrayManager*, uint32_t) {
    std::cout << "[VideoTextureService] built without FFmpeg (libav* not found at configure time); "
                 "video textures are unavailable. Install libavformat/libavcodec/libavutil and rebuild.\n";
    return false;
}

int VideoTextureService::loadVideo(const std::string&, const std::string&) { return -1; }
void VideoTextureService::unloadVideo(uint32_t) {}
uint32_t VideoTextureService::slotCapacity() const { return 0; }
VkImageView VideoTextureService::videoArrayView() const { return VK_NULL_HANDLE; }
VkSampler VideoTextureService::videoArraySampler() const { return VK_NULL_HANDLE; }
VkImageView VideoTextureService::videoDerivedArrayView() const { return VK_NULL_HANDLE; }
VkSampler VideoTextureService::videoDerivedArraySampler() const { return VK_NULL_HANDLE; }
uint32_t VideoTextureService::videoArrayWidth() const { return 0; }
uint32_t VideoTextureService::sampleLayer(uint32_t) const { return 0; }
ImTextureID VideoTextureService::previewTexture(uint32_t) { return 0; }
ImTextureID VideoTextureService::derivedPreviewTexture(uint32_t, uint32_t) { return 0; }
void VideoTextureService::invalidatePreviews() {}
void VideoTextureService::shutdown() {}
size_t VideoTextureService::count() const { return 0; }
bool VideoTextureService::empty() const { return true; }
VideoTextureService::VideoState VideoTextureService::state(size_t) const { return {}; }
std::vector<VideoTextureService::VideoState> VideoTextureService::states() const { return {}; }
void VideoTextureService::update(float) {}
void VideoTextureService::setVisible(bool) {}
void VideoTextureService::beginDeterministicPlayback() {}
void VideoTextureService::endDeterministicPlayback() {}
void VideoTextureService::onArraysRecreated() {}
void VideoTextureService::setPlaying(size_t, bool) {}
void VideoTextureService::setPlayingAll(bool) {}
void VideoTextureService::setLooping(size_t, bool) {}
void VideoTextureService::setRate(size_t, float) {}
void VideoTextureService::seek(size_t, double) {}
void VideoTextureService::seekAll(double) {}
void VideoTextureService::logDiagnostics() const {}
void VideoTextureService::runBenchmark(size_t, size_t) {}

#endif  // HAVE_FFMPEG
