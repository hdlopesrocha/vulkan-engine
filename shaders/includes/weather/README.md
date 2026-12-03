# `shaders/includes/weather/`

Weather-driven shader layers shared by the terrain raymarch and the solid
shading path. The CPU authoring block lives in
[`weather/SnowSettings.hpp`](../../../weather/SnowSettings.hpp) and is uploaded
through the canonical `SkyUniform` block (set 0 binding 6).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `Snow.glsl` | Dynamic ground snow: altitude/lapse temperature, organic temperature noise, slope gating, SDF height, base/field normal correction, coverage for albedo. |

## Model

Snow is **not** stored in the octree and is not a material texture. The
raymarch folds a procedural offset into the field:

```
F_snow(p) = F_terrain(p) - snowHeight(p, n_base)
```

so the isosurface, depth, shadows and SDF occlusion all sit on the snow
surface. The shading path blends the same coverage into albedo/roughness and
uses the snow-height gradient for the surface normal.

- Air temperature is `snowTemperatureC - lapseRateCPerKm * altitude`, plus a
  noise term that makes the mountain snow line organic.
- Coverage fades from 0 at `snowMeltTempC` to 1 at `snowFreezeTempC` and is
  multiplied by an upward-normal slope gate (`slopeStart`..`slopeFull`), so
  steep faces stay bare.
- Snow depth is `snowMaxHeight * amount * coverage * noise * flatness`; the
  marched field sees it as a real outward offset.
- Water roots never carry snow.

## Related documentation

- [../../../weather/README.md](../../../weather/README.md) — season/weather authors and the live snow block.
- [../../../docs/weather.md](../../../docs/weather.md) — design notes.
- [../octree/README.md](../octree/README.md) — the raymarch field it offsets.
- [../solid/README.md](../solid/README.md) — the shared surface shading.
