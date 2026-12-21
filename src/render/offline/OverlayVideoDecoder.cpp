#include "src/render/offline/OverlayVideoDecoder.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>
#include <vector>

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}
#endif

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

}  // namespace

#ifdef HAVE_FFMPEG

struct OverlayVideoDecoder::Impl {
    struct BufferedFrame {
        double pts = 0.0;
        std::vector<uint8_t> rgba;
    };

    std::string path;
    AVFormatContext* format = nullptr;
    AVCodecContext* codec = nullptr;
    SwsContext* sws = nullptr;
    AVPacket* packet = nullptr;
    AVFrame* decoded = nullptr;
    int streamIndex = -1;
    int width = 0;
    int height = 0;
    double duration = 0.0;
    double fallbackStep = 1.0 / 30.0;
    double nextFallbackPts = 0.0;
    bool inputEof = false;
    bool openFlag = false;
    std::deque<BufferedFrame> frames;

    ~Impl() { close(); }

    void close() {
        if (decoded) av_frame_free(&decoded);
        if (packet) av_packet_free(&packet);
        if (sws) sws_freeContext(sws);
        if (codec) avcodec_free_context(&codec);
        if (format) avformat_close_input(&format);
        sws = nullptr;
        frames.clear();
        openFlag = false;
        streamIndex = -1;
        width = height = 0;
        duration = 0.0;
    }

    bool convertFrame(AVFrame* frame, double pts, std::vector<uint8_t>& out,
                      std::string* error) {
        sws = sws_getCachedContext(sws, frame->width, frame->height,
                                   static_cast<AVPixelFormat>(frame->format),
                                   width, height, AV_PIX_FMT_RGBA,
                                   SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!sws) return fail(error, "cannot create video overlay scaler for '" + path + "'");
        out.assign(static_cast<size_t>(width) * height * 4, 0);
        uint8_t* dstData[4] = {out.data(), nullptr, nullptr, nullptr};
        int dstLinesize[4] = {width * 4, 0, 0, 0};
        sws_scale(sws, frame->data, frame->linesize, 0, height, dstData, dstLinesize);
        (void)pts;
        return true;
    }

    bool drainDecoder(std::string* error) {
        for (;;) {
            const int r = avcodec_receive_frame(codec, decoded);
            if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return true;
            if (r < 0) return fail(error, "failed to decode video overlay frame in '" + path + "'");
            double pts = 0.0;
            const int64_t rawPts = decoded->best_effort_timestamp != AV_NOPTS_VALUE
                                       ? decoded->best_effort_timestamp
                                       : decoded->pts;
            if (rawPts != AV_NOPTS_VALUE && streamIndex >= 0 &&
                format->streams[streamIndex]) {
                pts = static_cast<double>(rawPts) *
                      av_q2d(format->streams[streamIndex]->time_base);
            } else {
                pts = nextFallbackPts;
            }
            nextFallbackPts = pts + fallbackStep;
            BufferedFrame frame;
            frame.pts = pts;
            if (!convertFrame(decoded, pts, frame.rgba, error)) {
                av_frame_unref(decoded);
                return false;
            }
            frames.push_back(std::move(frame));
            av_frame_unref(decoded);
        }
    }

    bool ensureFrames(size_t count, std::string* error) {
        while (frames.size() < count && !inputEof) {
            const int r = av_read_frame(format, packet);
            if (r < 0) {
                // Flush delayed decoder frames.
                const int sr = avcodec_send_packet(codec, nullptr);
                if (sr < 0 && sr != AVERROR_EOF && sr != AVERROR(EAGAIN)) {
                    return fail(error, "failed to flush video overlay decoder for '" + path + "'");
                }
                if (!drainDecoder(error)) return false;
                inputEof = true;
                break;
            }
            if (packet->stream_index != streamIndex) {
                av_packet_unref(packet);
                continue;
            }
            int sr = avcodec_send_packet(codec, packet);
            if (sr == AVERROR(EAGAIN)) {
                if (!drainDecoder(error)) {
                    av_packet_unref(packet);
                    return false;
                }
                sr = avcodec_send_packet(codec, packet);
            }
            av_packet_unref(packet);
            if (sr < 0 && sr != AVERROR_EOF) {
                return fail(error, "failed to send video overlay packet for '" + path + "'");
            }
            if (!drainDecoder(error)) return false;
        }
        return true;
    }

    bool resetToStart(std::string* error) {
        frames.clear();
        nextFallbackPts = 0.0;
        inputEof = false;
        if (av_seek_frame(format, -1, 0, AVSEEK_FLAG_BACKWARD) < 0) {
            return fail(error, "cannot rewind video overlay '" + path + "'");
        }
        avcodec_flush_buffers(codec);
        return true;
    }
};

bool OverlayVideoDecoder::ffmpegAvailable() { return true; }

OverlayVideoDecoder::OverlayVideoDecoder() : impl_(std::make_unique<Impl>()) {}
OverlayVideoDecoder::~OverlayVideoDecoder() = default;

bool OverlayVideoDecoder::open(const std::string& path, std::string* error) {
    impl_->close();
    impl_->path = path;
    if (avformat_open_input(&impl_->format, path.c_str(), nullptr, nullptr) < 0) {
        return fail(error, "cannot open overlay video '" + path + "'");
    }
    if (avformat_find_stream_info(impl_->format, nullptr) < 0) {
        impl_->close();
        return fail(error, "cannot read video overlay stream info for '" + path + "'");
    }
    const int stream = av_find_best_stream(impl_->format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (stream < 0) {
        impl_->close();
        return fail(error, "overlay video has no video stream: '" + path + "'");
    }
    impl_->streamIndex = stream;
    AVStream* videoStream = impl_->format->streams[stream];
    const AVCodec* decoder = avcodec_find_decoder(videoStream->codecpar->codec_id);
    if (!decoder) {
        impl_->close();
        return fail(error, "no decoder for overlay video codec in '" + path + "'");
    }
    impl_->codec = avcodec_alloc_context3(decoder);
    if (!impl_->codec) {
        impl_->close();
        return fail(error, "cannot allocate video overlay decoder for '" + path + "'");
    }
    if (avcodec_parameters_to_context(impl_->codec, videoStream->codecpar) < 0 ||
        avcodec_open2(impl_->codec, decoder, nullptr) < 0) {
        impl_->close();
        return fail(error, "cannot open video overlay decoder for '" + path + "'");
    }
    impl_->codec->thread_count = std::max(1, std::min(4, impl_->codec->thread_count > 0 ? impl_->codec->thread_count : 2));
    impl_->width = impl_->codec->width;
    impl_->height = impl_->codec->height;
    if (impl_->width <= 0 || impl_->height <= 0) {
        impl_->close();
        return fail(error, "invalid overlay video dimensions in '" + path + "'");
    }
    if (impl_->format->duration != AV_NOPTS_VALUE && impl_->format->duration > 0) {
        impl_->duration = static_cast<double>(impl_->format->duration) / AV_TIME_BASE;
    } else if (videoStream->duration != AV_NOPTS_VALUE && videoStream->duration > 0) {
        impl_->duration = static_cast<double>(videoStream->duration) * av_q2d(videoStream->time_base);
    }
    const AVRational frameRate = av_guess_frame_rate(impl_->format, videoStream, nullptr);
    if (frameRate.num > 0 && frameRate.den > 0) {
        impl_->fallbackStep = static_cast<double>(frameRate.den) / frameRate.num;
    }
    impl_->packet = av_packet_alloc();
    impl_->decoded = av_frame_alloc();
    if (!impl_->packet || !impl_->decoded) {
        impl_->close();
        return fail(error, "cannot allocate video overlay buffers for '" + path + "'");
    }
    impl_->openFlag = true;
    return true;
}

bool OverlayVideoDecoder::frameAt(double timeSeconds, bool loop, const uint8_t*& pixels,
                                  int& width, int& height, std::string* error) {
    if (!impl_ || !impl_->openFlag) return fail(error, "overlay video decoder is not open");
    double local = std::max(0.0, timeSeconds);
    if (impl_->duration > 1.0e-6) {
        if (loop) {
            local = std::fmod(local, impl_->duration);
            if (local < 0.0) local += impl_->duration;
        } else {
            local = std::min(local, impl_->duration - 1.0e-4);
        }
    }
    if (impl_->frames.empty()) {
        if (!impl_->resetToStart(error)) return false;
        if (!impl_->ensureFrames(2, error)) return false;
    }
    if (impl_->frames.empty()) return fail(error, "overlay video contains no decodable frames: '" + impl_->path + "'");
    if (local + 1.0e-4 < impl_->frames.front().pts) {
        if (!impl_->resetToStart(error)) return false;
        if (!impl_->ensureFrames(2, error)) return false;
        if (impl_->frames.empty())
            return fail(error, "overlay video contains no decodable frames: '" + impl_->path + "'");
    }
    for (;;) {
        if (impl_->frames.size() < 2 && !impl_->inputEof) {
            if (!impl_->ensureFrames(2, error)) return false;
        }
        if (impl_->frames.size() >= 2 && impl_->frames[1].pts <= local + 1.0e-4) {
            impl_->frames.pop_front();
            continue;
        }
        break;
    }
    pixels = impl_->frames.front().rgba.data();
    width = impl_->width;
    height = impl_->height;
    return true;
}

double OverlayVideoDecoder::durationSeconds() const { return impl_ ? impl_->duration : 0.0; }
int OverlayVideoDecoder::width() const { return impl_ ? impl_->width : 0; }
int OverlayVideoDecoder::height() const { return impl_ ? impl_->height : 0; }
bool OverlayVideoDecoder::isOpen() const { return impl_ && impl_->openFlag; }

#else

struct OverlayVideoDecoder::Impl {};

bool OverlayVideoDecoder::ffmpegAvailable() { return false; }

OverlayVideoDecoder::OverlayVideoDecoder() = default;
OverlayVideoDecoder::~OverlayVideoDecoder() = default;

bool OverlayVideoDecoder::open(const std::string&, std::string* error) {
    return fail(error, "FFmpeg (libav*) is unavailable in this build; video overlay layers require FFmpeg");
}

bool OverlayVideoDecoder::frameAt(double, bool, const uint8_t*&, int&, int&, std::string* error) {
    return fail(error, "FFmpeg (libav*) is unavailable in this build; video overlay layers require FFmpeg");
}

double OverlayVideoDecoder::durationSeconds() const { return 0.0; }
int OverlayVideoDecoder::width() const { return 0; }
int OverlayVideoDecoder::height() const { return 0; }
bool OverlayVideoDecoder::isOpen() const { return false; }

#endif
