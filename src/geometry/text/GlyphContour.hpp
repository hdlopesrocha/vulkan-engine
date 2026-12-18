#pragma once

#include <vector>

#include "src/geometry/text/GlyphCurve.hpp"

// A closed outline contour (outer boundary or hole). The curves are stored in
// font order; the final curve ends at the contour's first point.
namespace text {

struct GlyphContour {
    std::vector<GlyphCurve> curves;
    bool closed = true;
};

} // namespace text
