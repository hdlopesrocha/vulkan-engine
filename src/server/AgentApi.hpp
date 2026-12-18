#pragma once

// Small dependency-free JSON + base64 helpers for the agent control API.
//
// The engine already ships a binary chunk protocol (ChunkProtocol.hpp) for the
// bundled viewer. Agent clients (LLM tools, scripts, `websocat`) are far easier
// to drive with line-oriented JSON, so WebServer accepts WebSocket *text*
// frames as JSON commands and replies with JSON text frames. It is a tiny
// value tree (Value.hpp) with a recursive-descent parser and a deterministic
// writer; nothing here depends on Vulkan, the scene or the transport.

#include "src/server/Value.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace agentjson {

// Parses one complete JSON value. On failure `error` describes the first
// syntax problem and the returned value is Null. UTF-8 input is passed through;
// \uXXXX escapes (including surrogate pairs) are encoded as UTF-8.
Value parse(std::string_view text, std::string& error);

// Deterministic compact writer (object keys sorted). Non-finite numbers become
// null, so a dump is always valid JSON.
std::string dump(const Value& value);

// Standard base64 (RFC 4648, no line breaks) for binary image payloads.
std::string base64Encode(const uint8_t* data, size_t size);
std::string base64Encode(const std::vector<uint8_t>& data);

} // namespace agentjson
