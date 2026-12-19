# Tiled scene windows

The scene tab bar can also act as a **tab switcher for a tiled multi-scene
workspace**. Every open pane renders its own scene live in the same frame; the
main single-scene stack remains the fallback when no pane is open.

## Controls

| Action | Where |
|---|---|
| Open the active scene in a tiled window | View > Open Active Scene in Window |
| Open every scene tab in a balanced tiling | View > Tile All Scenes in Windows |
| Maximize the focused scene | Pane header maximize (frame) icon / View > Maximize Focused Scene |
| Restore the tiled layout | Pane header restore (overlapping frames) icon / View > Restore Window Layout |
| Minimize a scene back to the tab bar | Pane header minimize (dash) icon / View > Minimize Focused Scene |
| Close a scene (and its tab) | Pane header close (cross) icon |
| Reopen a minimized scene | View > Scenes (the tab strip is hidden while tiling) |
| Close every scene window (return to the tabbed renderer) | View > Close All Scene Windows |
| Resize two neighbouring panes | Drag the divider between them |
| Focus/control a pane | Click inside the pane (focuses its scene and camera) |

While any pane is open the tab strip is hidden: the pane headers are the scene
titles, and the tiles start directly under the menu bar. Minimized scenes stay
alive in the scene manager; use **View > Scenes** to reopen them. When every
pane is minimized/closed, the normal tab strip returns.

The tab strip only queues `SwitchSceneTabCommand` on an actual mouse press on a
tab. ImGui's selected tab lags `SceneManager::activeIndex_` whenever a switch is
programmatic (new tab creation, menu/agent scene switch, content-load fallback),
so `ImGuiTabItemFlags_SetSelected` is used one-way to synchronise the strip to
the engine tab and never echoed back as a user switch. Treating the lagging
selection as a switch request makes two tabs ping-pong every frame, repeatedly
joining and discarding the active scene's raymarch build and restoring each
tab's camera.

## Rendering

The engine's `SceneRenderer` is a single-scene stack: one world, one octree
table, one set of offscreen targets. The window workspace therefore gives each
pane its own `SceneViewRenderer`:

* a private `OctreeRaymarchRenderer` (node-table revisions + SDF terrain pass),
* a per-view main uniform buffer (camera / projection / view position) and a
  copy of the static scene descriptor set with bindings 0, 19 and 20 redirected,
* three frame-in-flight colour/depth/final targets,
* a tiny fullscreen composite that fills misses with the shared sky equirect.

All visible panes are recorded into one async command buffer per frame into a
timeline semaphore (`tlViews`); the main command buffer waits on it before
ImGui samples the final images. The shared sky offscreen, materials, textures,
wind field and the SDF raymarch shader are reused.

The window path renders the SDF terrain (solid + water), material shading,
displacement/CSG and the SDF sun shadows. The single-scene path is still the
one that owns raster extras: vegetation, video layers, fire/SDF effects, brush
overlays and the full post-process chain. When every scene window is minimized,
the normal single-scene renderer takes over again with those effects.

## Resource lifetime

Pane size changes are debounced (0.18 s) while a divider is dragged. On a real
resize the old targets are destroyed after `vkDeviceWaitIdle`, and their ImGui
descriptor sets are removed first; the new images are seeded into
`SHADER_READ_ONLY_OPTIMAL` before the first SSR sample. Closing a pane waits for
the device and destroys the private renderer, its images and its ImGui
descriptors. Opening a pane builds its CPU raymarch table on the main thread;
the active scene reuses the already-built `raymarchTable_` instead of walking
its octree again.

## Headless validation

| Variable | Effect |
|---|---|
| `VULKAN_SCENE_WINDOW=1` | Open the active scene in a tiled window when content is ready |
| `VULKAN_SCENE_WINDOW_TEST=1` | Build a second Test tab and tile both scenes |
| `VULKAN_SCENE_WINDOW_ACTION=maximize\|minimize\|close\|restore\|closeall` | Apply the action four ready frames after tiling |
| `VULKAN_HIDE_WIDGETS=1` | Hide floating editor panels (including the Profiling and Stats widgets) but keep the tab bar and scene panes |

Example:

```
VULKAN_TEST_SCENE=1 VULKAN_TEST_SHAPE=29 VULKAN_TEST_SCENE_CLEAN=1 \
VULKAN_SCENE_WINDOW_TEST=1 VULKAN_HIDE_WIDGETS=1 VULKAN_BENCH_EXIT_AFTER=14 \
make run-debug
```
