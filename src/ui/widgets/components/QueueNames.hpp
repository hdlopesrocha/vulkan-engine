#pragma once

// Canonical display names for the logical GPU queues. Both queue widgets
// reference these constants instead of repeating string literals, so the role
// names cannot drift apart.
class QueueNames {
public:
static constexpr const char* Graphics     = "Graphics";
static constexpr const char* Present      = "Present";
static constexpr const char* Solid        = "Solid";
static constexpr const char* Water        = "Water";
static constexpr const char* Vegetation   = "Vegetation";
static constexpr const char* SDF          = "SDF";
static constexpr const char* BoundingBox  = "BoundingBox";
static constexpr const char* Geometry     = "Geometry";
static constexpr const char* Transfer     = "Transfer";
static constexpr const char* Brush        = "Brush";

};
