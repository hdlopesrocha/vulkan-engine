#include "src/render/offline/AudioClipDecoder.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}
#endif

namespace {

std::string avErrorString(int err) {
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

bool AudioClipDecoder::ffmpegAvailable() {
    return true;
}

bool AudioClipDecoder::decodeStereo(const std::string& path, int targetSampleRate,
                                    std::vector<float>& interleavedStereo,
                                    double& durationSeconds, std::string* error) {
    interleavedStereo.clear();
    durationSeconds = 0.0;
    if (targetSampleRate <= 0) targetSampleRate = 48000;

    AVFormatContext* fmt = nullptr;
    int r = avformat_open_input(&fmt, path.c_str(), nullptr, nullptr);
    if (r < 0) {
        if (error) *error = "cannot open audio '" + path + "': " + avErrorString(r);
        return false;
    }
    r = avformat_find_stream_info(fmt, nullptr);
    if (r < 0) {
        if (error) *error = "cannot probe audio '" + path + "': " + avErrorString(r);
        avformat_close_input(&fmt);
        return false;
    }
    const int streamIndex = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (streamIndex < 0) {
        if (error) *error = "no audio stream in '" + path + "'";
        avformat_close_input(&fmt);
        return false;
    }
    AVStream* stream = fmt->streams[streamIndex];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        if (error) *error = "no decoder for audio stream in '" + path + "'";
        avformat_close_input(&fmt);
        return false;
    }
    AVCodecContext* dec = avcodec_alloc_context3(codec);
    if (!dec) {
        if (error) *error = "out of memory allocating audio decoder";
        avformat_close_input(&fmt);
        return false;
    }
    if (avcodec_parameters_to_context(dec, stream->codecpar) < 0 ||
        avcodec_open2(dec, codec, nullptr) < 0) {
        if (error) *error = "cannot open audio decoder for '" + path + "'";
        avcodec_free_context(&dec);
        avformat_close_input(&fmt);
        return false;
    }

    SwrContext* swr = nullptr;
    AVChannelLayout inLayout{};
    if (dec->ch_layout.nb_channels > 0) {
        av_channel_layout_copy(&inLayout, &dec->ch_layout);
    } else {
        av_channel_layout_default(&inLayout, 2);
    }
    AVChannelLayout outLayout{};
    av_channel_layout_default(&outLayout, 2);
    swr = swr_alloc();
    if (!swr) {
        if (error) *error = "out of memory allocating audio resampler";
        av_channel_layout_uninit(&inLayout);
        av_channel_layout_uninit(&outLayout);
        avcodec_free_context(&dec);
        avformat_close_input(&fmt);
        return false;
    }
    av_opt_set_chlayout(swr, "in_chlayout", &inLayout, 0);
    av_opt_set_chlayout(swr, "out_chlayout", &outLayout, 0);
    av_opt_set_int(swr, "in_sample_rate", dec->sample_rate, 0);
    av_opt_set_int(swr, "out_sample_rate", targetSampleRate, 0);
    av_opt_set_sample_fmt(swr, "in_sample_fmt", dec->sample_fmt, 0);
    av_opt_set_sample_fmt(swr, "out_sample_fmt", AV_SAMPLE_FMT_FLT, 0);
    if (swr_init(swr) < 0) {
        if (error) *error = "cannot initialize audio resampler for '" + path + "'";
        swr_free(&swr);
        av_channel_layout_uninit(&inLayout);
        av_channel_layout_uninit(&outLayout);
        avcodec_free_context(&dec);
        avformat_close_input(&fmt);
        return false;
    }

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    std::vector<float> resampleBuffer;
    int64_t totalFramesOut = 0;
    bool ok = true;
    const int outChannels = 2;

    auto drainDecoder = [&]() {
        while (true) {
            const int rr = avcodec_receive_frame(dec, frame);
            if (rr == AVERROR(EAGAIN) || rr == AVERROR_EOF) break;
            if (rr < 0) {
                ok = false;
                if (error) *error = "audio decode error: " + avErrorString(rr);
                break;
            }
            const int inSamples = frame->nb_samples;
            const int64_t delay = swr_get_delay(swr, dec->sample_rate);
            const int outCapacity = static_cast<int>(
                av_rescale_rnd(delay + inSamples, targetSampleRate, dec->sample_rate, AV_ROUND_UP)) + 32;
            const int neededFloats = outCapacity * outChannels;
            if (static_cast<int>(resampleBuffer.size()) < neededFloats)
                resampleBuffer.resize(static_cast<size_t>(neededFloats));
            uint8_t* outPtrs[1] = {reinterpret_cast<uint8_t*>(resampleBuffer.data())};
            const int converted = swr_convert(
                swr, outPtrs, outCapacity,
                const_cast<const uint8_t**>(frame->extended_data), inSamples);
            if (converted < 0) {
                ok = false;
                if (error) *error = "audio resample error: " + avErrorString(converted);
                break;
            }
            if (converted > 0) {
                const size_t oldSize = interleavedStereo.size();
                interleavedStereo.resize(oldSize + static_cast<size_t>(converted) * outChannels);
                std::memcpy(interleavedStereo.data() + oldSize,
                            resampleBuffer.data(),
                            static_cast<size_t>(converted) * outChannels * sizeof(float));
                totalFramesOut += converted;
            }
            av_frame_unref(frame);
        }
    };

    while (ok) {
        const int rr = av_read_frame(fmt, pkt);
        if (rr == AVERROR_EOF) break;
        if (rr < 0) {
            ok = false;
            if (error) *error = "audio read error: " + avErrorString(rr);
            break;
        }
        if (pkt->stream_index == streamIndex) {
            const int sr = avcodec_send_packet(dec, pkt);
            if (sr == 0) drainDecoder();
            else if (sr != AVERROR(EAGAIN)) {
                ok = false;
                if (error) *error = "audio packet decode failed: " + avErrorString(sr);
            }
        }
        av_packet_unref(pkt);
    }
    if (ok) {
        avcodec_send_packet(dec, nullptr);
        drainDecoder();
        // Flush resampler delay.
        const int outCapacity = static_cast<int>(
            av_rescale_rnd(swr_get_delay(swr, targetSampleRate), targetSampleRate,
                           targetSampleRate, AV_ROUND_UP)) + 32;
        if (static_cast<int>(resampleBuffer.size()) < outCapacity * outChannels)
            resampleBuffer.resize(static_cast<size_t>(outCapacity * outChannels));
        uint8_t* flushPtrs[1] = {reinterpret_cast<uint8_t*>(resampleBuffer.data())};
        const int converted = swr_convert(swr, flushPtrs, outCapacity, nullptr, 0);
        if (converted > 0) {
            const size_t oldSize = interleavedStereo.size();
            interleavedStereo.resize(oldSize + static_cast<size_t>(converted) * outChannels);
            std::memcpy(interleavedStereo.data() + oldSize, resampleBuffer.data(),
                        static_cast<size_t>(converted) * outChannels * sizeof(float));
            totalFramesOut += converted;
        }
    }

    durationSeconds = fmt->duration > 0
        ? static_cast<double>(fmt->duration) / AV_TIME_BASE
        : (stream->duration > 0
               ? static_cast<double>(stream->duration) * av_q2d(stream->time_base)
               : static_cast<double>(totalFramesOut) / targetSampleRate);

    av_packet_free(&pkt);
    av_frame_free(&frame);
    swr_free(&swr);
    av_channel_layout_uninit(&inLayout);
    av_channel_layout_uninit(&outLayout);
    avcodec_free_context(&dec);
    avformat_close_input(&fmt);
    if (!ok) interleavedStereo.clear();
    return ok;
}

bool AudioClipDecoder::extractWaveform(const std::string& path, int buckets,
                                       std::vector<float>& peaks,
                                       double& durationSeconds, std::string* error) {
    peaks.clear();
    durationSeconds = 0.0;
    if (buckets <= 0) buckets = 256;
    std::vector<float> pcm;
    if (!decodeStereo(path, 48000, pcm, durationSeconds, error)) return false;
    const size_t frames = pcm.size() / 2;
    peaks.assign(static_cast<size_t>(buckets), 0.0f);
    if (frames == 0) return true;
    for (int b = 0; b < buckets; ++b) {
        const size_t start = static_cast<size_t>(
            (static_cast<double>(b) * static_cast<double>(frames)) / buckets);
        size_t end = static_cast<size_t>(
            (static_cast<double>(b + 1) * static_cast<double>(frames)) / buckets);
        if (end <= start) end = std::min(frames, start + 1);
        float peak = 0.0f;
        for (size_t i = start; i < end; ++i) {
            peak = std::max(peak, std::fabs(pcm[i * 2]));
            peak = std::max(peak, std::fabs(pcm[i * 2 + 1]));
        }
        peaks[static_cast<size_t>(b)] = std::clamp(peak, 0.0f, 1.0f);
    }
    return true;
}

#else  // !HAVE_FFMPEG

bool AudioClipDecoder::ffmpegAvailable() { return false; }

bool AudioClipDecoder::decodeStereo(const std::string&, int,
                                    std::vector<float>& interleavedStereo,
                                    double& durationSeconds, std::string* error) {
    interleavedStereo.clear();
    durationSeconds = 0.0;
    if (error) *error = "FFmpeg (libav*) is unavailable in this build";
    return false;
}

bool AudioClipDecoder::extractWaveform(const std::string&, int,
                                       std::vector<float>& peaks,
                                       double& durationSeconds, std::string* error) {
    peaks.clear();
    durationSeconds = 0.0;
    if (error) *error = "FFmpeg (libav*) is unavailable in this build";
    return false;
}

#endif  // HAVE_FFMPEG
