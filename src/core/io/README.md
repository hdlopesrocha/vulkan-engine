# `src/core/io/`

Vulkan-free I/O and network helpers used across all layers.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `FileReader.hpp/.cpp` | Static whole-file loader (`readFile`). |
| `GeoJsonValue.hpp/.cpp` | Minimal dependency-free JSON/GeoJSON document model and parser. |
| `JsonWriter.hpp/.cpp` | Deterministic pretty-printing JSON writer (stable key order, shortest round-trip numbers) used by animation projects and render manifests. |
| `DocumentJson.hpp/.cpp` | Dependency-free deterministic JSON document helpers shared by `.vksettings`, `.vkscene`, `.vkweather`, `.vkmodel`, `.vkanim` and terrain configuration codecs (`documentJsonWrite/String/Member/SetMember/Read*/Equal/ParseOrNull/Hash/IsFiniteNumber`). |
| `GltfWriter.hpp/.cpp` | Self-contained glTF 2.0 binary writer (aligned views, primitives, embedded images, PBR materials). |
| `WsClient.hpp/.cpp`, `WsSha1.hpp` | Blocking masked WebSocket client and RFC 6455 SHA-1/Base64 handshake helper. |
