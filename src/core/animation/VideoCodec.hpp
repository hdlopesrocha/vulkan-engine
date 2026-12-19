#pragma once

#include <string_view>

enum class VideoCodec {
    H264 = 0,
    H265 = 1
};

inline const char* videoCodecName(VideoCodec codec) {
    switch (codec) {
        case VideoCodec::H264: return "h264";
        case VideoCodec::H265: return "h265";
    }
    return "h264";
}

inline bool videoCodecFromName(const char* name, VideoCodec& out) {
    if (!name) return false;
    if (std::string_view(name) == "h264") { out = VideoCodec::H264; return true; }
    if (std::string_view(name) == "h265" || std::string_view(name) == "hevc") {
        out = VideoCodec::H265;
        return true;
    }
    return false;
}
