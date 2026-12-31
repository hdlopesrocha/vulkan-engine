# Foliage parameter assets (`.vkfoliage` v2)

One `vulkan-foliage` v2 document per tree asset (v1 documents load with neutral
defaults). Holds the complete `tree::FoliageParameters` configuration: enabled
switch, material base, cluster placement/density/seed, architecture/
distribution mode, extended leaf/cluster shape (Round/Elliptic/Lanceolate/
Lobed/Needle/Compound/Serrated/Palmate/Cordate/Paddle), surface bump, palette
(primary/secondary/young/old/sun/shadow/spring/autumn/winter), morphology
(serration/tip/curvature/midrib/veins/compound leaflets), orientation/fill
densities, seasonal density scales + evergreen flag, and wind response. Loaded
by `FoliageDocument` and referenced by relative path from each `.vktree`.
These sidecars remain v2 and store no semantic tree-material binding; a v3
`.vktree` keeps its six-slot `parameters.materials` separate, and loading the
sidecar populates only `parameters.foliage`.
