#version 460

// Task M7 opt-in tile-local primary traversal vertex shader.
// One 6-vertex quad per instance; instance index is a 2D Morton key over the
// padded 128x128 16-pixel-tile grid (x even key bits, y odd key bits).
// Valid quads cover exactly their 16x16 (or clipped edge) pixel tile using the
// same NDC mapping and viewport as the production fullscreen triangle. Padded
// instances emit a zero-area degenerate primitive pair and cover no pixels.
// The production trace fragment shader still computes gl_FragCoord-based rays
// and writes the exact same hit/depth attachments; no traversal math changes.
// The push-constant block matches OctreeRaymarchPush (72 B base fields) so the
// same per-frame push payload is shared with the fragment stage.
layout(push_constant) uniform OctreeRaymarchPush {
    vec4 viewport;
    uint rootCount;
    uint tableVersion;
    uint nodeCount;
    uint flags;
    uint hiddenRootMask;
    uint primarySteps;
    float opacityThreshold;
    uint visibilityFlags;
    uint opacityLayers;
    float visibilityWeightEpsilon;
    uint transportFlags;
    uint transportMediumSteps;
    float transportContributionEpsilon;
    uint primaryRootMask;
} pc;

const uint kTileSize = 16u;
const uint kPadBits = 7u;

const vec2 kCorners[6] = vec2[](
    vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
    vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));

void main() {
    uint inst = gl_InstanceIndex;
    uint tx = 0u;
    uint ty = 0u;
    for (uint b = 0u; b < kPadBits; ++b) {
        tx |= ((inst >> (2u * b)) & 1u) << b;
        ty |= ((inst >> (2u * b + 1u)) & 1u) << b;
    }
    float width = max(pc.viewport.x, 1.0);
    float height = max(pc.viewport.y, 1.0);
    uint tilesX = (uint(width) + kTileSize - 1u) / kTileSize;
    uint tilesY = (uint(height) + kTileSize - 1u) / kTileSize;
    if (tx >= tilesX || ty >= tilesY) {
        gl_Position = vec4(2.0, 2.0, 0.0, 1.0);
        return;
    }
    float x0 = float(tx * kTileSize);
    float y0 = float(ty * kTileSize);
    float x1 = min(x0 + float(kTileSize), width);
    float y1 = min(y0 + float(kTileSize), height);
    vec2 c = kCorners[uint(gl_VertexIndex) % 6u];
    float px = mix(x0, x1, c.x);
    float py = mix(y0, y1, c.y);
    float ndcX = px / width * 2.0 - 1.0;
    float ndcY = py / height * 2.0 - 1.0;
    gl_Position = vec4(ndcX, ndcY, 0.0, 1.0);
}
