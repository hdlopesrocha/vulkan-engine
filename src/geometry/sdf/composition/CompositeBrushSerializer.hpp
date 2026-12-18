#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "src/geometry/sdf/composition/CompositeBrush.hpp"

// Binary, versioned serialization of the authoritative CPU composition.
// The compiled GPU program is deliberately not serialized: it is regenerated
// after deserialization by CompositeBrushCompiler.
std::vector<uint8_t> serializeCompositeBrush(const CompositeBrush& brush);

bool deserializeCompositeBrush(std::span<const uint8_t> data, CompositeBrush& out);
