#pragma once

#include <cstdint>
#include <istream>
#include <ostream>
#include <type_traits>

namespace weather::detail {

// Internal binary helpers for the scene weather block. Values are written
// verbatim (little-endian on the supported hosts) and POD blocks carry their
// byte size so a struct-layout change is rejected instead of misread.
template <typename T>
void writeValue(std::ostream& out, const T& value) {
    static_assert(std::is_trivially_copyable_v<T>,
                  "weather serialization requires trivially copyable values");
    out.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

template <typename T>
bool readValue(std::istream& in, T& value) {
    static_assert(std::is_trivially_copyable_v<T>,
                  "weather serialization requires trivially copyable values");
    in.read(reinterpret_cast<char*>(&value), sizeof(T));
    return static_cast<bool>(in);
}

template <typename T>
void writeBlock(std::ostream& out, const T& value) {
    static_assert(std::is_trivially_copyable_v<T>,
                  "weather serialization requires trivially copyable blocks");
    const uint32_t size = static_cast<uint32_t>(sizeof(T));
    writeValue(out, size);
    writeValue(out, value);
}

template <typename T>
bool readBlock(std::istream& in, T& value) {
    static_assert(std::is_trivially_copyable_v<T>,
                  "weather serialization requires trivially copyable blocks");
    uint32_t size = 0;
    if (!readValue(in, size)) return false;
    if (size != sizeof(T)) {
        // Skip the incompatible block so a caller can decide whether the rest
        // of the bundle is still usable, then report the mismatch.
        in.seekg(static_cast<std::streamoff>(size), std::ios::cur);
        return false;
    }
    return readValue(in, value);
}

} // namespace weather::detail
