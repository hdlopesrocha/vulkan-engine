# `docs/reports/renderdoc/data/procedural_test/`

Evidence for [`../../procedural_testshape_slowdown.md`](../../procedural_testshape_slowdown.md):
the TestShape Cube (`base 57`, loaded vs procedural) RenderDoc capture
comparison, the `[Bench]` GPU timings and the shader-size/SPIR-V comparison.

## Files

| File | Contents |
|---|---|
| `capture_loaded.json` | RenderDoc XML-derived command/resource counts and shader module sizes for the loaded-texture TestShape capture (`frame 11643`, 2,200,270,647 B `.rdc`). |
| `capture_proc.json` | Same for the procedural-texture TestShape capture (`frame 13395`, 2,204,471,496 B `.rdc`). Only binding 45's profile-table content and the material brush index differ; the command/resource counts and shader module sizes are identical. |
| `timings.csv` | `[Bench]` rows from the headless runs: default camera and fullscreen Cube, loaded vs procedural, Minimal flat, primary-step/visibility A/Bs, `VULKAN_DISPLACEMENT=1` and the pre-procedural octree-SPIR-V control. |
| `shader_sizes.json` | Old (`c71fe61a`, pre-procedural) vs current `OctreeRaymarch*` SPIR-V sizes, disassembly line counts and key opcode/function counts. |

The 2.1 GB `.rdc` files and 4.2 MB XML exports stay outside the repository;
the thumbnails extracted from the two captures are under
`../../figures/procedural_test/`.

## Reproduction

See the report's commands. In short:

```sh
# headless timing on the default TestShape Cube
VULKAN_TEST_SCENE=1 VULKAN_TEST_MATERIAL_BASE=57 VULKAN_TEST_MATERIAL_PROC=0 \
  VULKAN_HIDE_UI=1 VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER=8 ./bin/app
# swap PROC=1 for the procedural (MSB) brush

# RenderDoc capture (trigger after the raymarch table is published)
renderdoccmd capture -c /tmp/opencode/proc_rdoc/loaded -d bin -w ./app --local
# with the rdtrigger shim waiting for "raymarch table:" and
# VULKAN_TEST_SCENE=1 VULKAN_TEST_MATERIAL_BASE=57 VULKAN_TEST_MATERIAL_PROC=0/1
renderdoccmd convert -f loaded_frame*.rdc -i rdc -c xml -o loaded.xml
python3 docs/reports/renderdoc/tools/parse_capture_iteration4.py loaded.xml loaded_frame*.rdc loaded
```
