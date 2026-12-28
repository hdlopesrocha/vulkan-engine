#pragma once

#include <cstdint>

// Static lake classification from basin outlet/connectivity and area.
enum class HydrologyLakeClass : std::uint8_t {
    Pond = 0,
    Lake = 1,
    ClosedBasin = 2,
    Count
};

const char* hydrologyLakeClassName(HydrologyLakeClass value);
