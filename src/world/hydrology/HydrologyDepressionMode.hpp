#pragma once

// Depression handling strategy. PreserveBasins fills a separate routing
// surface for priority-flood drainage while retaining natural depressions as
// lake/flood/wetland candidates (the original heights are never flattened).
// FillOnly uses the filled routing surface without creating lake bodies.
// RawSinks routes on the original terrain and leaves local sinks as terminal
// closed basins/outlets.
enum class HydrologyDepressionMode : unsigned char {
    PreserveBasins = 0,
    FillOnly = 1,
    RawSinks = 2,
    Count
};

const char* hydrologyDepressionModeName(HydrologyDepressionMode value);
bool hydrologyDepressionModeFromName(const char* name,
                                     HydrologyDepressionMode& out);
