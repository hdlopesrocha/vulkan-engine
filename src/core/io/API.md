# `src/core/io/` API

| Header | Public contract |
|---|---|
| `FileReader.hpp` | `FileReader::readFile(path)` returns file bytes in a `std::vector<char>`. |
| `GeoJsonValue.hpp` | `GeoJsonValue` recursive JSON value/parser (`parse`, object/array/string/number accessors). |
| `GltfWriter.hpp` | `GltfWriter` aligned glTF buffer builder (`addMesh`, material/image registration, `write`). |
| `WsClient.hpp` | `WsClient` blocking connect/send/receive with masking, fragmentation and compression handling. |
| `WsSha1.hpp` | RFC 6455 SHA-1/Base64 handshake helpers. |
| `JsonWriter.hpp` | `JsonWriter` deterministic pretty JSON writer: `beginObject/endObject`, `beginArray/endArray`, `key`, `string`, `number`, `integer`, `boolean`, `nullValue`, `raw`, `str()`. |
