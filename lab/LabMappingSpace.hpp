#pragma once

#include <cstdint>

enum class LabMappingSpace : uint32_t {
    World = 0,
    Object = 1,
};

inline constexpr uint32_t kLabMappingSpaceCount = 2u;
const char* labMappingSpaceName(LabMappingSpace space);
