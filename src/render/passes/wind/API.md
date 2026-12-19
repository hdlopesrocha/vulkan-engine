# `src/render/passes/wind/` API

Public surface of the wind visualization renderers: GPU particle trails and the depth-clipped velocity isosurface overlay.

## Classes

### `WindRenderer` (`WindRenderer.hpp`)

Advects GPU particles through the shared wind field and draws fading time-stamped trails; derives from `Renderer`.
- `static constexpr uint32_t kMaxParticles = 4096`, `kTrailCapacity = 192`; `static constexpr float kTrailSampleInterval = 1.0f / 24.0f`.
- `WindRenderer() = default` — constructs an inactive renderer.
- `~WindRenderer() override` — calls `cleanup(nullptr)`.
- `void init(VulkanApp* app)` — creates the compute and trail pipelines, descriptors, persistent particle/trail buffers and per-frame parameter UBOs.
- `void dispatch(... , VkBuffer windFieldBuffer, bool windEnabled, bool simulate = true)` — records the particle step and the compute→vertex/fragment barrier; `enabled == false` or a null field buffer records nothing and disables `render()`. `simulate=false` only prepares the draw state for deterministic offline temporal sub-samples (the base output frame has already advanced the simulation).
- `void resetState(VulkanApp* app)` — deterministic offline reset: clears particle/trail/speed buffers (transfer fill + transfer→compute barrier), resets the seed counter to 0 and deactivates the renderer.
- `void render(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIdx, bool enabled, const WindParticlesSettings& settings)` — records the blended trail draw; must run inside the final swapchain rendering scope after the composite.
- `void cleanup(VulkanApp* app) override` — destroys the per-frame parameter buffers and the persistent particle/trail buffers; pipeline, layout and descriptor objects are reclaimed by `VulkanResourceManager`.
- `static uint32_t trailSegments(float durationSeconds)` — trail segments drawn per particle for the requested duration; mirrored by `WindTrail.vert`.

### `WindRaymarchRenderer` (`WindRaymarchRenderer.hpp`)

Fullscreen raymarch of `|wind|` as an isosurface overlay clipped by scene depth; derives from `Renderer`.
- `WindRaymarchRenderer() = default` — constructs an inactive renderer.
- `~WindRaymarchRenderer() override` — calls `cleanup(nullptr)`.
- `void init(VulkanApp* app)` — creates the pipeline, depth sampler, descriptors and per-frame parameter UBOs.
- `void prepare(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIdx, bool enabled, const WindRaymarchSettings& settings, const glm::mat4& invViewProjection, const glm::vec3& cameraPosition, VkImageView sceneDepthView, VkBuffer windFieldBuffer, float timeSeconds)` — streams the parameter UBO, refreshes the per-slot descriptors and records the host→fragment visibility barrier; must run outside any rendering scope.
- `void render(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIdx, bool enabled)` — records the alpha-blended overlay; requires a rendering scope whose color attachment matches the swapchain format plus a `D32` depth attachment.
- `void cleanup(VulkanApp* app) override` — destroys the per-frame parameter buffers and drops the pipeline/sampler/descriptor handles; those objects are reclaimed by `VulkanResourceManager`.

### `ParticlePhysicsSim` (`ParticlePhysicsSim.hpp`)

GPU water-droplet particle simulation (used through `DropletController`; state is device-local, Jacobi solver over the shared octree SDF region).
- `static constexpr uint32_t kMaxParticles = 8192`, `kGridBuckets = 8192`, `kGridMaxPerBucket = 64`, `kMaxRegionNodes = 262144`.
- `void init(VulkanApp*)` / `void destroy(VulkanApp*)`, `void uploadRegion(const std::vector<OctreeGpuNode>&)`, `void setParticleShape(float radius, float mass)`, `void requestReset()`, `void resetDeterministic(uint32_t seed = 1u)` — deterministic offline reset with fixed seed (default 1) and `resetPending = true` for pre-roll/direct-frame reproducibility.
- `void dispatch(VkCommandBuffer cmd, float substepSeconds, const Config& cfg)` — records spawn/integrate/hash/contact/finalize compute passes; `float terrainHeightAt(float x, float z) const`; `Stats readStats()`; `Probe probeParticles()`; `bool ready() const`; `VkBuffer stateBuffer() const`.

## Structs and enums

None declared in this folder. `WindParticlesSettings` comes from [`../../../types/WindParticlesSettings.hpp`](../../../types/WindParticlesSettings.hpp) and `WindRaymarchSettings` from [`../../../types/WindRaymarchSettings.hpp`](../../../types/WindRaymarchSettings.hpp).

## Free functions

None declared in this folder.

## Contracts

- `WindRenderer::dispatch()` and `WindRaymarchRenderer::prepare()` must be recorded before the dynamic-rendering scope opens; compute dispatch and host-visibility barriers are illegal inside one. Their `render()` calls record inside the final swapchain scope after the post-process composite and before ImGui.
- Both renderers read the shared wind-field buffer at set 0 binding 27; descriptors are rewritten only when the bound field buffer or scene-depth view handle changes.
- `WindRenderer` keeps one persistent device-local particle + trail simulation across frames (trails must survive the frame ring); parameter UBOs and descriptor sets are per frame in flight. `render()` gates on the preceding `dispatch()` having recorded a step.
- `WindRenderer` particle capacity is `kMaxParticles`; settings above it are clamped. `WindRaymarchRenderer::render()` gates on the preceding `prepare()`.
- See [`README.md`](README.md), [`../vegetation/API.md`](../vegetation/API.md) and [`../../ubo/WindField.hpp`](../../ubo/WindField.hpp).
