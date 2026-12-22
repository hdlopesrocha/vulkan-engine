# Foliage parameter assets (`.vkfoliage`)

One `vulkan-foliage` v1 document per tree asset. Holds the complete
`tree::FoliageParameters` configuration (enabled switch, material base, cluster
placement/density/seed, architecture/distribution mode, shape, surface bump,
palette, seasonal response and LOD-related sizes). Loaded by
`FoliageDocument` and referenced by relative path from each `.vktree`.
