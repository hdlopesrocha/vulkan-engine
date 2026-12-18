# `src/world/scenes/remote/protocol/`

Binary chunk-streaming wire protocol records shared by `RemoteScene` and the headless server.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `ChunkProtocol.cpp` | 47 = auto-detect gzip/zlib (16+MAX_WBITS is gzip-only; 47 handles both). |
| `ChunkProtocol.hpp` | Binary + gzipped wire protocol between the headless server and the web UI. |
| `ChunkRecord.hpp` | hpp source |
| `MeshData.hpp` | On-demand tessellated chunk geometry (positions are xyz triplets, brush |
| `SceneMetaLayer.hpp` | Scene-level metadata for render clients (LoD rung gate setup + layer |
