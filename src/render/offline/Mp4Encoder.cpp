#include "src/render/offline/Mp4Encoder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <cctype>

#include "src/render/offline/AudioClipDecoder.hpp"
#include "src/render/offline/ExportRecovery.hpp"

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}
#endif

#include <stb/stb_image.h>

namespace {

uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) |
           (static_cast<uint16_t>(p[1]) << 8u);
}
uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8u) |
           (static_cast<uint32_t>(p[2]) << 16u) |
           (static_cast<uint32_t>(p[3]) << 24u);
}
int32_t readI32(const uint8_t* p) { return static_cast<int32_t>(readU32(p)); }
uint64_t readU64(const uint8_t* p) {
    return static_cast<uint64_t>(readU32(p)) |
           (static_cast<uint64_t>(readU32(p + 4)) << 32u);
}
float halfToFloat(uint16_t h) {
    const uint32_t sign = (static_cast<uint32_t>(h) & 0x8000u) << 16u;
    uint32_t exp = (h >> 10u) & 0x1fu;
    uint32_t mant = h & 0x03ffu;
    uint32_t bits = 0;
    if (exp == 0) {
        if (mant == 0) {
            bits = sign;
        } else {
            exp = 127u - 14u;
            while ((mant & 0x0400u) == 0u) {
                mant <<= 1u;
                --exp;
            }
            mant &= 0x03ffu;
            bits = sign | (exp << 23u) | (mant << 13u);
        }
    } else if (exp == 31u) {
        bits = sign | 0x7f800000u | (mant << 13u);
    } else {
        bits = sign | ((exp + (127u - 15u)) << 23u) | (mant << 13u);
    }
    float out = 0.0f;
    std::memcpy(&out, &bits, sizeof(out));
    return out;
}
uint8_t linearToSrgb8(float v) {
    if (!(v > 0.0f)) return 0;
    const double lin = std::min(1.0, static_cast<double>(v));
    const double s = (lin <= 0.0031308) ? (lin * 12.92)
                                        : (1.055 * std::pow(lin, 1.0 / 2.4) - 0.055);
    return static_cast<uint8_t>(std::lround(std::clamp(s, 0.0, 1.0) * 255.0));
}

// Reads the encoder's own minimal uncompressed scanline half-float EXR layout
// (A/B/G/R HALF, compression none, lineOrder increasing Y) and returns sRGB
// RGBA8 pixels. Other channel sets/orders listed in the header are accepted
// as long as they are HALF or FLOAT scanline channels and uncompressed.
bool loadExrFrameAsSrgb(const std::string& path, uint32_t expectedW,
                        uint32_t expectedH, std::vector<uint8_t>& rgba,
                        std::string* error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (error) *error = "cannot open EXR frame: " + path;
        return false;
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)),
                              std::istreambuf_iterator<char>());
    if (data.size() < 8 || readU32(data.data()) != 0x01312f76u ||
        (readU32(data.data() + 4) & 0xffu) != 2u) {
        if (error) *error = "invalid EXR header: " + path;
        return false;
    }
    struct Channel {
        std::string name;
        int pixelType = 1; // 0 UINT, 1 HALF, 2 FLOAT
        int32_t xSampling = 1;
        int32_t ySampling = 1;
    };
    std::vector<Channel> channels;
    int width = 0, height = 0;
    int compression = -1;
    int lineOrder = 0;
    size_t pos = 8;
    auto readCString = [&](std::string& out) -> bool {
        const size_t start = pos;
        while (pos < data.size() && data[pos] != 0) ++pos;
        if (pos >= data.size()) return false;
        out.assign(reinterpret_cast<const char*>(data.data() + start),
                   pos - start);
        ++pos;
        return true;
    };
    bool sawDataWindow = false;
    for (;;) {
        std::string name, type;
        if (!readCString(name)) {
            if (error) *error = "truncated EXR header: " + path;
            return false;
        }
        if (name.empty()) break;
        if (!readCString(type) || pos + 4 > data.size()) {
            if (error) *error = "truncated EXR attribute: " + path;
            return false;
        }
        const int32_t size = readI32(data.data() + pos);
        pos += 4;
        if (size < 0 || pos + static_cast<size_t>(size) > data.size()) {
            if (error) *error = "invalid EXR attribute size: " + path;
            return false;
        }
        const size_t attrEnd = pos + static_cast<size_t>(size);
        if (name == "channels" && type == "chlist") {
            size_t cp = pos;
            channels.clear();
            while (cp < attrEnd && data[cp] != 0) {
                Channel ch;
                const size_t start = cp;
                while (cp < attrEnd && data[cp] != 0) ++cp;
                if (cp >= attrEnd) break;
                ch.name.assign(reinterpret_cast<const char*>(data.data() + start),
                               cp - start);
                ++cp;
                if (cp + 16 > attrEnd) break;
                ch.pixelType = readI32(data.data() + cp);
                ch.xSampling = readI32(data.data() + cp + 8);
                ch.ySampling = readI32(data.data() + cp + 12);
                cp += 16;
                channels.push_back(ch);
            }
        } else if (name == "dataWindow" && type == "box2i" && size >= 16) {
            int v[4] = {0, 0, 0, 0};
            for (int i = 0; i < 4; ++i)
                v[i] = readI32(data.data() + pos + i * 4);
            width = v[2] - v[0] + 1;
            height = v[3] - v[1] + 1;
            sawDataWindow = true;
        } else if (name == "compression" && type == "compression" && size >= 1) {
            compression = data[pos];
        } else if (name == "lineOrder" && type == "lineOrder" && size >= 1) {
            lineOrder = data[pos];
        }
        pos = attrEnd;
    }
    if (!sawDataWindow || width <= 0 || height <= 0 ||
        static_cast<uint32_t>(width) != expectedW ||
        static_cast<uint32_t>(height) != expectedH) {
        if (error) *error = "EXR frame size mismatch at " + path;
        return false;
    }
    if (compression != 0) {
        if (error) *error = "unsupported compressed EXR frame: " + path;
        return false;
    }
    if (channels.empty()) {
        if (error) *error = "EXR frame has no channels: " + path;
        return false;
    }
    size_t bytesPerPixel = 0;
    for (const Channel& ch : channels) {
        if (ch.xSampling != 1 || ch.ySampling != 1 ||
            (ch.pixelType != 1 && ch.pixelType != 2)) {
            if (error) *error = "unsupported EXR channel layout: " + path;
            return false;
        }
        bytesPerPixel += (ch.pixelType == 1) ? 2u : 4u;
    }
    const uint64_t offsetTablePos = pos;
    if (offsetTablePos + static_cast<uint64_t>(height) * 8u > data.size()) {
        if (error) *error = "truncated EXR offset table: " + path;
        return false;
    }
    if (lineOrder != 0) {
        // Increasing Y is what the encoder writes; still accept decreasing by
        // mapping each block's stored y coordinate to the destination row.
    }
    rgba.assign(static_cast<size_t>(width) * height * 4u, 0);
    const size_t scanlineBytes = static_cast<size_t>(width) * bytesPerPixel;
    for (int y = 0; y < height; ++y) {
        const uint64_t offset = readU64(data.data() + offsetTablePos +
                                        static_cast<size_t>(y) * 8u);
        if (offset + 8u + scanlineBytes > data.size()) {
            if (error) *error = "truncated EXR scanline: " + path;
            return false;
        }
        const int32_t storedY = readI32(data.data() + offset);
        const int32_t dataSize = readI32(data.data() + offset + 4);
        if (dataSize < 0 || static_cast<size_t>(dataSize) < scanlineBytes) {
            if (error) *error = "invalid EXR scanline size: " + path;
            return false;
        }
        const int dstY = (storedY >= 0 && storedY < height) ? storedY : y;
        const uint8_t* row = data.data() + offset + 8;
        for (int x = 0; x < width; ++x) {
            float r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;
            bool hasR = false, hasG = false, hasB = false;
            size_t cp = static_cast<size_t>(x) * bytesPerPixel;
            for (const Channel& ch : channels) {
                float v = 0.0f;
                if (ch.pixelType == 1) {
                    v = halfToFloat(readU16(row + cp));
                    cp += 2;
                } else {
                    const uint32_t bits = readU32(row + cp);
                    std::memcpy(&v, &bits, sizeof(v));
                    cp += 4;
                }
                if (ch.name == "R") { r = v; hasR = true; }
                else if (ch.name == "G") { g = v; hasG = true; }
                else if (ch.name == "B") { b = v; hasB = true; }
                else if (ch.name == "A") { a = v; }
            }
            if (!hasR || !hasG || !hasB) {
                if (error) *error = "EXR frame lacks RGB channels: " + path;
                return false;
            }
            const size_t di = (static_cast<size_t>(dstY) * width + x) * 4u;
            rgba[di + 0] = linearToSrgb8(r);
            rgba[di + 1] = linearToSrgb8(g);
            rgba[di + 2] = linearToSrgb8(b);
            rgba[di + 3] = static_cast<uint8_t>(std::lround(
                std::clamp(static_cast<double>(a), 0.0, 1.0) * 255.0));
        }
    }
    return true;
}

std::string lowercaseExtension(const std::string& path) {
    const std::filesystem::path p(path);
    std::string ext = p.extension().string();
    for (char& c : ext)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}

std::string ffError(int err) {
#ifdef HAVE_FFMPEG
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(err, buf, sizeof(buf));
    return std::string(buf);
#else
    (void)err;
    return "FFmpeg unavailable";
#endif
}

}  // namespace

#ifdef HAVE_FFMPEG

struct Mp4Encoder::Impl {
    struct StoredPacket {
        AVPacket* packet = nullptr;
        AVRational sourceTimeBase{1, 1};
        double seconds = 0.0;
    };

    Config config;
    std::string finalOutputPath;
    std::string writingPath;
    AVFormatContext* format = nullptr;
    AVCodecContext* videoCodec = nullptr;
    AVStream* videoStream = nullptr;
    AVCodecContext* audioCodec = nullptr;
    AVStream* audioStream = nullptr;
    SwsContext* sws = nullptr;
    AVFrame* videoFrame = nullptr;
    std::vector<StoredPacket> packets;
    int64_t nextVideoPts = 0;
    int videoFramesWritten = 0;
    bool headerWritten = false;
    bool finished = false;
    bool finalized = false;

    ~Impl() {
        cleanup();
        if (!finalized && !writingPath.empty()) {
            std::error_code ec;
            std::filesystem::remove(writingPath, ec);
        }
    }

    void cleanup() {
        for (StoredPacket& p : packets) {
            if (p.packet) av_packet_free(&p.packet);
        }
        packets.clear();
        if (sws) { sws_freeContext(sws); sws = nullptr; }
        if (videoFrame) { av_frame_free(&videoFrame); videoFrame = nullptr; }
        if (audioCodec) { avcodec_free_context(&audioCodec); audioCodec = nullptr; }
        if (videoCodec) { avcodec_free_context(&videoCodec); videoCodec = nullptr; }
        if (format) {
            if (format->pb && !(format->oformat->flags & AVFMT_NOFILE)) {
                avio_closep(&format->pb);
            }
            avformat_free_context(format);
            format = nullptr;
        }
        videoStream = nullptr;
        audioStream = nullptr;
        headerWritten = false;
        finished = false;
    }

    bool collectPackets(AVCodecContext* codec, AVStream* stream, int streamIndex,
                        std::string* error) {
        while (true) {
            AVPacket* pkt = av_packet_alloc();
            if (!pkt) {
                if (error) *error = "out of memory allocating packet";
                return false;
            }
            const int r = avcodec_receive_packet(codec, pkt);
            if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) {
                av_packet_free(&pkt);
                break;
            }
            if (r < 0) {
                av_packet_free(&pkt);
                if (error) *error = "encoder receive failed: " + ffError(r);
                return false;
            }
            pkt->stream_index = streamIndex;
            StoredPacket stored;
            stored.packet = pkt;
            stored.sourceTimeBase = codec->time_base;
            stored.seconds = static_cast<double>(pkt->pts) * av_q2d(codec->time_base);
            packets.push_back(stored);
        }
        (void)stream;
        return true;
    }

    bool encodeAudioMixStub(std::string* error) { (void)error; return true; }

    bool encodeAudio(std::string* error) {
        if (!audioCodec || !audioStream) return true;
        const double secondsPerFrame = static_cast<double>(config.frameRateDenominator) /
                                       static_cast<double>(config.frameRateNumerator);
        const double totalSeconds = static_cast<double>(videoFramesWritten) * secondsPerFrame;
        const int sampleRate = 48000;
        const size_t totalSamples = totalSeconds > 0.0
            ? static_cast<size_t>(std::llround(totalSeconds * sampleRate))
            : 0;
        if (totalSamples == 0) return true;

        std::vector<float> mix(totalSamples * 2, 0.0f);
        std::map<std::string, std::vector<float>> decodedCache;
        std::map<std::string, double> durationCache;
        for (const AudioTrack& track : config.audioTracks) {
            if (track.muted) continue;
            for (const AudioClip& clip : track.clips) {
                if (clip.path.empty()) continue;
                auto it = decodedCache.find(clip.path);
                if (it == decodedCache.end()) {
                    std::vector<float> pcm;
                    double duration = 0.0;
                    std::string decodeError;
                    if (!AudioClipDecoder::decodeStereo(clip.path, sampleRate, pcm,
                                                        duration, &decodeError)) {
                        if (error) *error = "audio decode failed: " + decodeError;
                        return false;
                    }
                    durationCache[clip.path] = duration;
                    it = decodedCache.emplace(clip.path, std::move(pcm)).first;
                }
                const std::vector<float>& pcm = it->second;
                const double sourceDuration = durationCache[clip.path];
                const double trimStart = std::max(0.0, clip.trimStart);
                const double trimEnd = clip.trimEnd > 0.0
                    ? std::min(clip.trimEnd, sourceDuration)
                    : sourceDuration;
                const double clipDur = std::max(0.0, trimEnd - trimStart);
                if (clipDur <= 0.0) continue;
                const double clipTimelineStart = clip.startTime - config.timelineStartSeconds;
                const int64_t outStart = std::llround(clipTimelineStart * sampleRate);
                const int64_t srcStart = std::llround(trimStart * sampleRate);
                const int64_t srcFrames = static_cast<int64_t>(pcm.size() / 2);
                const int64_t clipFrames = std::min<int64_t>(
                    std::llround(clipDur * sampleRate),
                    std::max<int64_t>(0, srcFrames - srcStart));
                const float gain = std::max(0.0f, clip.volume) * std::max(0.0f, track.gain);
                for (int64_t n = 0; n < clipFrames; ++n) {
                    const int64_t outIndex = outStart + n;
                    if (outIndex < 0 || outIndex >= static_cast<int64_t>(totalSamples)) continue;
                    const double localTime = static_cast<double>(n) / sampleRate;
                    float env = 1.0f;
                    if (clip.fadeIn > 1e-6f)
                        env *= static_cast<float>(std::min(1.0, localTime / clip.fadeIn));
                    if (clip.fadeOut > 1e-6f) {
                        const double remaining = clipDur - localTime;
                        env *= static_cast<float>(std::max(0.0, std::min(1.0, remaining / clip.fadeOut)));
                    }
                    const size_t srcIndex = static_cast<size_t>(srcStart + n) * 2;
                    if (srcIndex + 1 >= pcm.size()) break;
                    const float g = gain * env;
                    mix[static_cast<size_t>(outIndex) * 2 + 0] += pcm[srcIndex + 0] * g;
                    mix[static_cast<size_t>(outIndex) * 2 + 1] += pcm[srcIndex + 1] * g;
                }
            }
        }

        const int frameSize = audioCodec->frame_size > 0 ? audioCodec->frame_size : 1024;
        AVFrame* frame = av_frame_alloc();
        if (!frame) {
            if (error) *error = "out of memory allocating audio frame";
            return false;
        }
        frame->nb_samples = frameSize;
        frame->format = audioCodec->sample_fmt;
        frame->sample_rate = audioCodec->sample_rate;
        av_channel_layout_copy(&frame->ch_layout, &audioCodec->ch_layout);
        if (av_frame_get_buffer(frame, 0) < 0) {
            av_frame_free(&frame);
            if (error) *error = "cannot allocate audio frame buffer";
            return false;
        }
        const bool planarFloat = audioCodec->sample_fmt == AV_SAMPLE_FMT_FLTP;
        for (size_t pos = 0; pos < totalSamples; pos += static_cast<size_t>(frameSize)) {
            if (av_frame_make_writable(frame) < 0) {
                av_frame_free(&frame);
                if (error) *error = "cannot make audio frame writable";
                return false;
            }
            const size_t count = std::min(static_cast<size_t>(frameSize), totalSamples - pos);
            if (planarFloat) {
                for (int ch = 0; ch < 2; ++ch) {
                    float* dst = reinterpret_cast<float*>(frame->data[ch]);
                    std::fill(dst, dst + frameSize, 0.0f);
                    for (size_t i = 0; i < count; ++i)
                        dst[i] = mix[(pos + i) * 2 + static_cast<size_t>(ch)];
                }
            } else {
                float* dst = reinterpret_cast<float*>(frame->data[0]);
                std::fill(dst, dst + frameSize * 2, 0.0f);
                std::memcpy(dst, mix.data() + pos * 2, count * 2 * sizeof(float));
            }
            frame->pts = static_cast<int64_t>(pos);
            int sr = avcodec_send_frame(audioCodec, frame);
            if (sr < 0) {
                av_frame_free(&frame);
                if (error) *error = "audio encode failed: " + ffError(sr);
                return false;
            }
            if (!collectPackets(audioCodec, audioStream, 1, error)) {
                av_frame_free(&frame);
                return false;
            }
        }
        av_frame_free(&frame);
        int sr = avcodec_send_frame(audioCodec, nullptr);
        if (sr < 0 && sr != AVERROR_EOF) {
            if (error) *error = "audio encoder flush failed: " + ffError(sr);
            return false;
        }
        return collectPackets(audioCodec, audioStream, 1, error);
    }
};

bool Mp4Encoder::ffmpegAvailable() { return true; }

bool Mp4Encoder::codecAvailable(VideoCodec codec) {
    const char* name = codec == VideoCodec::H265 ? "libx265" : "libx264";
    return avcodec_find_encoder_by_name(name) != nullptr;
}

Mp4Encoder::Mp4Encoder() = default;
Mp4Encoder::~Mp4Encoder() { abort(); }

int Mp4Encoder::framesWritten() const {
    return impl_ ? impl_->videoFramesWritten : 0;
}

bool Mp4Encoder::begin(const Config& config, std::string* error) {
    abort();
    if (config.outputPath.empty()) {
        if (error) *error = "MP4 output path is empty";
        return false;
    }
    if (config.width == 0 || config.height == 0 ||
        (config.width & 1u) != 0 || (config.height & 1u) != 0) {
        if (error) *error = "MP4 output resolution must be non-zero and even";
        return false;
    }
    if (config.frameRateNumerator <= 0 || config.frameRateDenominator <= 0) {
        if (error) *error = "MP4 frame rate must be positive";
        return false;
    }
    auto impl = std::make_unique<Impl>();
    impl->config = config;
    impl->finalOutputPath = config.outputPath;
    // Encode into a sibling temp container and atomically replace the final
    // path only after the trailer is written, so interrupted/failed encodes
    // never leave a partial MP4 or destroy a previous completed export.
    impl->writingPath = config.outputPath + ".tmp.mp4";
    impl->videoFramesWritten = 0;
    impl->nextVideoPts = 0;

    const char* codecName = config.codec == VideoCodec::H265 ? "libx265" : "libx264";
    const AVCodec* encoder = avcodec_find_encoder_by_name(codecName);
    if (!encoder) {
        if (error) *error = std::string("FFmpeg video encoder unavailable: ") + codecName;
        return false;
    }
    try {
        std::filesystem::path outPath(config.outputPath);
        if (outPath.has_parent_path()) std::filesystem::create_directories(outPath.parent_path());
        std::error_code ec;
        std::filesystem::remove(impl->writingPath, ec);
    } catch (...) {
    }
    int r = avformat_alloc_output_context2(&impl->format, nullptr, "mp4", impl->writingPath.c_str());
    if (r < 0 || !impl->format) {
        if (error) *error = "cannot create MP4 output context: " + ffError(r);
        return false;
    }
    impl->videoCodec = avcodec_alloc_context3(encoder);
    if (!impl->videoCodec) {
        if (error) *error = "cannot allocate video encoder context";
        return false;
    }
    AVCodecContext* vc = impl->videoCodec;
    vc->width = static_cast<int>(config.width);
    vc->height = static_cast<int>(config.height);
    vc->pix_fmt = AV_PIX_FMT_YUV420P;
    vc->time_base = AVRational{static_cast<int>(config.frameRateDenominator),
                               static_cast<int>(config.frameRateNumerator)};
    vc->framerate = AVRational{static_cast<int>(config.frameRateNumerator),
                               static_cast<int>(config.frameRateDenominator)};
    vc->gop_size = std::max(1, static_cast<int>(std::llround(
        static_cast<double>(config.frameRateNumerator) /
        static_cast<double>(config.frameRateDenominator))));
    vc->max_b_frames = 0;
    vc->color_primaries = AVCOL_PRI_BT709;
    vc->color_trc = AVCOL_TRC_BT709;
    vc->colorspace = AVCOL_SPC_BT709;
    vc->color_range = AVCOL_RANGE_MPEG;
    vc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (config.bitrateKbps > 0) {
        vc->bit_rate = static_cast<int64_t>(config.bitrateKbps) * 1000;
    }
    if (!config.preset.empty())
        av_opt_set(vc->priv_data, "preset", config.preset.c_str(), 0);
    if (config.bitrateKbps <= 0) {
        const std::string crf = std::to_string(std::clamp(config.crf, 0, 51));
        if (av_opt_set(vc->priv_data, "crf", crf.c_str(), 0) < 0) {
            std::fprintf(stderr, "[Mp4Encoder] warning: encoder %s has no crf option\n", codecName);
        }
    }
    av_opt_set(vc->priv_data, "bf", "0", 0);
    r = avcodec_open2(vc, encoder, nullptr);
    if (r < 0) {
        if (error) *error = std::string("cannot open video encoder ") + codecName + ": " + ffError(r);
        return false;
    }
    impl->videoStream = avformat_new_stream(impl->format, nullptr);
    if (!impl->videoStream) {
        if (error) *error = "cannot create video stream";
        return false;
    }
    impl->videoStream->time_base = vc->time_base;
    impl->videoStream->avg_frame_rate = vc->framerate;
    impl->videoStream->r_frame_rate = vc->framerate;
    if (avcodec_parameters_from_context(impl->videoStream->codecpar, vc) < 0) {
        if (error) *error = "cannot copy video codec parameters";
        return false;
    }

    bool hasAudio = config.audioEnabled && !config.audioTracks.empty();
    if (hasAudio) {
        bool anyClip = false;
        for (const AudioTrack& t : config.audioTracks)
            for (const AudioClip& c : t.clips)
                if (!c.path.empty()) anyClip = true;
        if (!anyClip) hasAudio = false;
    }
    if (hasAudio) {
        const AVCodec* aac = avcodec_find_encoder(AV_CODEC_ID_AAC);
        if (!aac) {
            if (error) *error = "FFmpeg AAC encoder is unavailable";
            return false;
        }
        impl->audioCodec = avcodec_alloc_context3(aac);
        if (!impl->audioCodec) {
            if (error) *error = "cannot allocate AAC encoder context";
            return false;
        }
        AVCodecContext* ac = impl->audioCodec;
        ac->sample_rate = 48000;
        av_channel_layout_default(&ac->ch_layout, 2);
        ac->sample_fmt = aac->sample_fmts ? aac->sample_fmts[0] : AV_SAMPLE_FMT_FLTP;
        ac->bit_rate = static_cast<int64_t>(std::max(32, config.audioBitrateKbps)) * 1000;
        ac->time_base = AVRational{1, 48000};
        ac->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        r = avcodec_open2(ac, aac, nullptr);
        if (r < 0) {
            if (error) *error = "cannot open AAC encoder: " + ffError(r);
            return false;
        }
        impl->audioStream = avformat_new_stream(impl->format, nullptr);
        if (!impl->audioStream) {
            if (error) *error = "cannot create audio stream";
            return false;
        }
        impl->audioStream->time_base = ac->time_base;
        if (avcodec_parameters_from_context(impl->audioStream->codecpar, ac) < 0) {
            if (error) *error = "cannot copy audio codec parameters";
            return false;
        }
    }

    if (!(impl->format->oformat->flags & AVFMT_NOFILE)) {
        r = avio_open(&impl->format->pb, impl->writingPath.c_str(), AVIO_FLAG_WRITE);
        if (r < 0) {
            if (error) *error = "cannot open MP4 output file: " + ffError(r);
            return false;
        }
    }
    r = avformat_write_header(impl->format, nullptr);
    if (r < 0) {
        if (error) *error = "cannot write MP4 header: " + ffError(r);
        return false;
    }
    impl->headerWritten = true;

    impl->sws = sws_getContext(static_cast<int>(config.width), static_cast<int>(config.height),
                               AV_PIX_FMT_RGBA, static_cast<int>(config.width),
                               static_cast<int>(config.height), AV_PIX_FMT_YUV420P,
                               SWS_BICUBIC, nullptr, nullptr, nullptr);
    if (!impl->sws) {
        if (error) *error = "cannot create RGBA->YUV420P converter";
        return false;
    }
    // Full-range RGB input -> limited-range BT.709 YUV output.
    sws_setColorspaceDetails(impl->sws, sws_getCoefficients(SWS_CS_ITU709), 1,
                             sws_getCoefficients(SWS_CS_ITU709), 0, 0, 1 << 16, 1 << 16);

    impl->videoFrame = av_frame_alloc();
    if (!impl->videoFrame) {
        if (error) *error = "cannot allocate video frame";
        return false;
    }
    impl->videoFrame->width = static_cast<int>(config.width);
    impl->videoFrame->height = static_cast<int>(config.height);
    impl->videoFrame->format = AV_PIX_FMT_YUV420P;
    if (av_frame_get_buffer(impl->videoFrame, 0) < 0) {
        if (error) *error = "cannot allocate video frame buffer";
        return false;
    }
    impl_ = std::move(impl);
    return true;
}

bool Mp4Encoder::addFrame(const uint8_t* rgba, std::string* error) {
    if (!impl_ || !impl_->headerWritten || impl_->finished) {
        if (error) *error = "MP4 encoder is not open";
        return false;
    }
    if (!rgba) {
        if (error) *error = "MP4 encoder received null frame pixels";
        return false;
    }
    Impl& im = *impl_;
    if (av_frame_make_writable(im.videoFrame) < 0) {
        if (error) *error = "video frame not writable";
        return false;
    }
    const uint8_t* src[4] = {rgba, nullptr, nullptr, nullptr};
    int srcStride[4] = {static_cast<int>(im.config.width * 4), 0, 0, 0};
    sws_scale(im.sws, src, srcStride, 0, static_cast<int>(im.config.height),
              im.videoFrame->data, im.videoFrame->linesize);
    im.videoFrame->pts = im.nextVideoPts++;
    im.videoFrame->color_primaries = AVCOL_PRI_BT709;
    im.videoFrame->color_trc = AVCOL_TRC_BT709;
    im.videoFrame->colorspace = AVCOL_SPC_BT709;
    im.videoFrame->color_range = AVCOL_RANGE_MPEG;
    int r = avcodec_send_frame(im.videoCodec, im.videoFrame);
    if (r < 0) {
        if (error) *error = "video encode failed: " + ffError(r);
        return false;
    }
    if (!im.collectPackets(im.videoCodec, im.videoStream, 0, error)) {
        // receive loop returns EAGAIN normally; collectPackets returns true.
        return false;
    }
    ++im.videoFramesWritten;
    return true;
}

bool Mp4Encoder::finish(std::string* error) {
    if (!impl_ || !impl_->headerWritten || impl_->finished) {
        if (error) *error = "MP4 encoder is not open";
        return false;
    }
    Impl& im = *impl_;
    int r = avcodec_send_frame(im.videoCodec, nullptr);
    if (r < 0 && r != AVERROR_EOF) {
        if (error) *error = "video encoder flush failed: " + ffError(r);
        return false;
    }
    if (!im.collectPackets(im.videoCodec, im.videoStream, 0, error)) return false;
    if (!im.encodeAudio(error)) return false;

    std::stable_sort(im.packets.begin(), im.packets.end(),
                     [](const Impl::StoredPacket& a, const Impl::StoredPacket& b) {
                         if (std::fabs(a.seconds - b.seconds) > 1e-9)
                             return a.seconds < b.seconds;
                         return a.packet->stream_index < b.packet->stream_index;
                     });
    for (Impl::StoredPacket& stored : im.packets) {
        AVPacket* pkt = stored.packet;
        AVStream* stream = im.format->streams[pkt->stream_index];
        av_packet_rescale_ts(pkt, stored.sourceTimeBase, stream->time_base);
        pkt->pos = -1;
        r = av_interleaved_write_frame(im.format, pkt);
        if (r < 0) {
            if (error) *error = "MP4 mux write failed: " + ffError(r);
            return false;
        }
    }
    r = av_write_trailer(im.format);
    if (r < 0) {
        if (error) *error = "MP4 trailer write failed: " + ffError(r);
        return false;
    }
    im.finished = true;
    im.cleanup();
    std::string finalizeError;
    if (!ExportRecovery::finalizeAtomicFile(im.writingPath, im.finalOutputPath,
                                            &finalizeError)) {
        if (error) *error = finalizeError;
        return false;
    }
    im.finalized = true;
    impl_.reset();
    return true;
}

void Mp4Encoder::abort() {
    if (!impl_) return;
    // Impl's destructor closes the container and removes the temporary output;
    // any previously completed final MP4 is preserved untouched.
    impl_.reset();
}

bool Mp4Encoder::encodeImageFiles(const Config& config,
                                  const std::vector<std::string>& files,
                                  const std::function<void(int, int)>& progress,
                                  const std::function<bool()>& cancelled,
                                  std::string* error) {
    Mp4Encoder encoder;
    if (!encoder.begin(config, error)) return false;
    const int total = static_cast<int>(files.size());
    std::vector<uint8_t> exrPixels;
    for (int i = 0; i < total; ++i) {
        if (cancelled && cancelled()) {
            encoder.abort();
            if (error) *error = "MP4 encoding cancelled";
            return false;
        }
        const std::string& file = files[static_cast<size_t>(i)];
        int w = 0, h = 0, channels = 0;
        unsigned char* stbiPixels = nullptr;
        const uint8_t* framePixels = nullptr;
        if (lowercaseExtension(file) == ".exr") {
            std::string exrError;
            if (!loadExrFrameAsSrgb(file, config.width, config.height,
                                    exrPixels, &exrError)) {
                encoder.abort();
                if (error) *error = exrError;
                return false;
            }
            framePixels = exrPixels.data();
        } else {
            stbiPixels = stbi_load(file.c_str(), &w, &h, &channels, 4);
            if (!stbiPixels) {
                encoder.abort();
                if (error) *error = "cannot read image sequence frame: " + file;
                return false;
            }
            if (static_cast<uint32_t>(w) != config.width ||
                static_cast<uint32_t>(h) != config.height) {
                stbi_image_free(stbiPixels);
                encoder.abort();
                if (error) *error = "image sequence frame size mismatch at " + file;
                return false;
            }
            framePixels = stbiPixels;
        }
        std::string addError;
        if (!encoder.addFrame(framePixels, &addError)) {
            if (stbiPixels) stbi_image_free(stbiPixels);
            encoder.abort();
            if (error) *error = addError;
            return false;
        }
        if (stbiPixels) stbi_image_free(stbiPixels);
        if (progress) progress(i + 1, total);
    }
    return encoder.finish(error);
}

#else  // !HAVE_FFMPEG

struct Mp4Encoder::Impl {};

bool Mp4Encoder::ffmpegAvailable() { return false; }
bool Mp4Encoder::codecAvailable(VideoCodec) { return false; }
Mp4Encoder::Mp4Encoder() = default;
Mp4Encoder::~Mp4Encoder() = default;
int Mp4Encoder::framesWritten() const { return 0; }

bool Mp4Encoder::begin(const Config&, std::string* error) {
    if (error) *error = "FFmpeg (libav*) is unavailable in this build; MP4 encoding is unavailable";
    return false;
}
bool Mp4Encoder::addFrame(const uint8_t*, std::string* error) {
    if (error) *error = "FFmpeg (libav*) is unavailable in this build";
    return false;
}
bool Mp4Encoder::finish(std::string* error) {
    if (error) *error = "FFmpeg (libav*) is unavailable in this build";
    return false;
}
void Mp4Encoder::abort() {}
bool Mp4Encoder::encodeImageFiles(const Config&,
                                  const std::vector<std::string>&,
                                  const std::function<void(int, int)>&,
                                  const std::function<bool()>&, std::string* error) {
    if (error) *error = "FFmpeg (libav*) is unavailable in this build; MP4 encoding is unavailable";
    return false;
}

#endif  // HAVE_FFMPEG
