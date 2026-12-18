// CPU contract test for the experimental Shared Virtual SDF Octree mirror
// structs/constants. The GPU shader layout is validated by static_assert in
// VirtualSdfCacheGpu.hpp and by the headless GPU test; this test pins the
// host-side constants used by the renderer/pipeline setup.

#include <cstddef>
#include <cstdio>

#include "src/render/gpu/ssbo/VirtualSdfCacheGpu.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const char* what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

} // namespace

int main() {
    check(sizeof(VirtualSdfCacheEntryGpu) == 40, "cache entry is 40 bytes");
    check(kVirtualSdfCacheEntryBytes == 40, "cache entry byte constant");
    check(offsetof(VirtualSdfCacheEntryGpu, key0) == 0, "key0 offset");
    check(offsetof(VirtualSdfCacheEntryGpu, state) == 24, "state offset");
    check(offsetof(VirtualSdfCacheEntryGpu, lower) == 28, "lower offset");
    check(offsetof(VirtualSdfCacheEntryGpu, upper) == 32, "upper offset");
    check(offsetof(VirtualSdfCacheEntryGpu, flags) == 36, "flags offset");
    check(kVirtualSdfStatsCount == 32, "stats word count");
    check(kVirtualSdfFlagLocal == 1u && kVirtualSdfFlagShared == 2u &&
              kVirtualSdfFlagStats == 4u,
          "flags bits");
    check(kVirtualSdfMaxDepthLimit == 6, "max depth limit");
    check(kVirtualSdfStackCap == 32, "stack capacity");
    if (g_failures == 0)
        std::printf("virtual_sdf_octree_test: %d checks, 0 failures\n", g_checks);
    else
        std::printf("virtual_sdf_octree_test: %d checks, %d failures\n",
                    g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
