#pragma once

#include <cstdint>
#include <string>

// Structured frontend diagnostic. `code` is a stable machine key; `message`
// is human-readable. Diagnostics do not implicitly fail a plan unless no
// pronounceable words remain.
struct EnglishDiagnostic {
    std::string code;
    std::string token;
    std::string message;
    uint32_t offset = 0;
};
