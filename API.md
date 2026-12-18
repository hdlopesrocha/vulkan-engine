# Vulkan Engine API

Entry-point reference for the two executables and the top-level `MyApp` class.
Class/function references for each subsystem live in the folder `API.md` files
linked from the folder READMEs; start at the documentation map in
[README.md](README.md#documentation).

## Executables

### `bin/app` — `main(int argc, char** argv)` (`src/app/MyApp.cpp`)

Constructs `MyApp`, applies CLI overrides, then calls `VulkanApp::run()`.

| Flag | Effect |
|------|--------|
| `--remote=HOST:PORT`, `--remote HOST:PORT` | Connect to a chunk-streaming server; overrides `VULKAN_REMOTE`. |
| `--local` | Skip the remote connection and use the local scene. |
| `--serve`, `--serve=PORT` | Enable the HTTP/WebSocket agent server (default port 8090). |
| `--scene PATH` | Load a `.scene` bundle (also `VULKAN_SCENE`). |
| `--headless` | Hide the window and UI. |
| `--hide-window`, `--hide-ui` | Hide only the window or only the ImGui overlay. |

### `bin/server` — `main(int argc, char** argv)` (`src/server/main.cpp`)

CPU-only chunk/export server. `--vulkan` re-executes `bin/app` for rendering and
the live agent API.

| Flag | Effect |
|------|--------|
| `--port`, `-p`, `--port=N` | HTTP/WebSocket port (default 8080, `CHUNK_PORT`). |
| `--scene PATH`, `--scene=PATH` | Load a scene bundle instead of the procedural Main scene. |
| `--generate` | Force the procedural scene even when a bundle exists. |
| `--export-glb PATH` | Export the tessellated octree as `.glb` and exit. |
| `--export-blend PATH` | Export the `.glb` + JSON + Blender setup and save a `.blend`. |
| `--vulkan`, `--render`, `--gpu` | Hand over to `bin/app --serve`. |

## `MyApp`

`class MyApp : public VulkanApp, public IEventHandler, public scene::SceneHost`
(declared in `src/app/MyApp.hpp`, with its frame orchestration and `main()` in
`src/app/MyApp.cpp`). Owns application state and records the frame; `VulkanApp` owns the
device, swapchain and frame loop. The public POD records it used to nest now
live one-per-header in [`src/app/API.md`](src/app/API.md) (raymarch/sampling results,
foliage ranges), [`src/world/scenes/API.md`](src/world/scenes/API.md) (`LandmarkLayer`) and
[`src/render/passes/sceneview/API.md`](src/render/passes/sceneview/API.md)
(`SceneViewState`).

- `bool setup() override` — compatibility path: pumps `setupStep()` until the
  staged bring-up completes.
- `bool setupStep() override` — advances one boot stage per frame; returns false
  while asynchronous work (texture decode, renderer/init groups) is pending.
- `void updateBoot(float) override` — pumps boot-only per-frame work before the
  normal update loop starts.
- `void update(float deltaTime) override` — scene/content updates, brush apply,
  stream drain, camera/controller input and per-frame UBO upload.
- `void preRenderPass(VkCommandBuffer&) override` — records the cull, sky, solid,
  vegetation, SDF/debug, video and brush passes and their synchronization.
- `void draw(VkCommandBuffer&) override` — records the composite, overlays and
  ImGui for the active frame.
- `void onEvent(const EventPtr&) override` — handles camera, brush, window,
  fullscreen and graphics-quality events.
- Headless graphics preset override: `VULKAN_GRAPHICS_QUALITY=maximum|minimal`
  selects the boot preset (the interactive default stays Minimal) and is
  re-applied after scene loads. Explicit headless gates override the preset:
  `VULKAN_SHADOWS`/`VULKAN_NO_SHADOWS`, `VULKAN_NO_REFLECTIONS`,
  `VULKAN_NO_REFRACTIONS`, `VULKAN_DIFFUSE_GI`, `VULKAN_CLOUDS`,
  `VULKAN_GRASS`/`VULKAN_NO_VEG`, `VULKAN_DROPLETS`/`VULKAN_NO_DROPLETS`,
  `VULKAN_WIND_RAYMARCH`; `VULKAN_ATMOSPHERE_RAYS` overrides the preset's
  atmospheric-ray gate. Surface texture mapping headless overrides:
  `VULKAN_SURFACE_MAPPING_MODE=triplanar|sdf|spline` (assigns that algorithm
  to every material), `VULKAN_SURFACE_MAPPING_MATERIAL_MODE=<material>:<mode>`,
  `VULKAN_SURFACE_MAPPING_STATS=1`, `VULKAN_SURFACE_MAPPING_SCENE=1`
  (dedicated A–E test scene), `VULKAN_SURFACE_MAPPING_DEBUG_SEEDS=1`.

Key owned state: `Settings settings`, `SceneRenderer* sceneRenderer`,
`std::unique_ptr<scene::SceneManager> sceneManager_`, `World* world`,
`std::unique_ptr<app::AgentController> agent_` (JSON command queues, with
`app::AgentContext` borrowing the live state and MyApp callbacks), the layer
documents and the `RemoteScene`/`LocalScene` selection. Public helpers exposed
to widgets and loaders are documented in the folder API files for `src/world/scenes/`,
`src/core/io/` and `src/render/scene/`.

## Folder API index

| Area | API |
|------|-----|
| Application, scenes, loaders | [src/app/API.md](src/app/API.md), [src/world/scenes/API.md](src/world/scenes/API.md), [src/core/io/API.md](src/core/io/API.md) |
| 3D models and trees | [src/world/API.md](src/world/API.md), [src/world/trees/API.md](src/world/trees/API.md) |
| Rendering infrastructure | [src/render/API.md](src/render/API.md), [src/render/scene/API.md](src/render/scene/API.md) |
| Renderers | [src/render/passes/octree/API.md](src/render/passes/octree/API.md), [sky](src/render/passes/sky/API.md), [water](src/render/passes/water/API.md), [vegetation](src/render/passes/vegetation/API.md), [foliage](src/render/passes/foliage/API.md), [post](src/render/passes/post/API.md) |
| Foliage | [src/world/trees/foliage/API.md](src/world/trees/foliage/API.md) |
| Shader interfaces | [shaders/API.md](shaders/API.md), [shaders/includes/API.md](shaders/includes/API.md), [shaders/types/API.md](shaders/types/API.md) |
| World data | [src/geometry/octree/API.md](src/geometry/octree/API.md), [src/geometry/sdf/API.md](src/geometry/sdf/API.md), [src/world/trees/API.md](src/world/trees/API.md), [src/core/math/API.md](src/core/math/API.md), [src/geometry/brushes/API.md](src/geometry/brushes/API.md) |
| Materials and vegetation rules | [src/geometry/materials/API.md](src/geometry/materials/API.md), [src/world/vegetation/API.md](src/world/vegetation/API.md) |
| Surface texture mapping | [src/geometry/mapping/API.md](src/geometry/mapping/API.md), [src/core/types/API.md](src/core/types/API.md) (`SurfaceMappingMode`, `Settings`) |
| Scene-owned lights and weather | [src/world/lighting/API.md](src/world/lighting/API.md), [src/world/scenes/API.md](src/world/scenes/API.md) |
| Weather and seasons | [src/world/weather/API.md](src/world/weather/API.md) |
| Services and server | [src/geometry/procedural/API.md](src/geometry/procedural/API.md), [src/server/API.md](src/server/API.md), [src/server/web/src/API.md](src/server/web/src/API.md) |
| UI | [src/ui/widgets/API.md](src/ui/widgets/API.md), [src/core/events/API.md](src/core/events/API.md) |

## Contracts

- `MyApp` is the single owner of application/UI state; renderers and services
  are non-owning pointers/references configured during boot.
- Boot is staged and non-blocking: `setupStep()` may return false for many
  frames while uploads/compiles run. Do not call `setup()` in the frame loop.
- The two executables share `src/core/io/` and `src/server/`; the CPU-only server must not
  link Vulkan/ImGui code.
- Keep this file and the folder `API.md` files in sync with public signatures;
  the maintenance rule is in [AGENTS.md](AGENTS.md#documentation).
