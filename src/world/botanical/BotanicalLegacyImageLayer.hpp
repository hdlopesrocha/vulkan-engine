#pragma once

#include <string>

// Strongly typed index in the loaded source-image texture-array domain. It is
// validated against the actual scene.vktextures catalogue and is deliberately
// not interchangeable with BotanicalProceduralBase.
class BotanicalLegacyImageLayer {
public:
    BotanicalLegacyImageLayer() = default;

    static bool fromIndex(int index, BotanicalLegacyImageLayer& out,
                          std::string* error = nullptr);
    static int catalogueSize();
    static std::string packName(int index);

    int index() const { return value_; }
    bool valid() const { return value_ >= 0; }
    friend bool operator==(const BotanicalLegacyImageLayer&,
                           const BotanicalLegacyImageLayer&) = default;

private:
    explicit BotanicalLegacyImageLayer(int index) : value_(index) {}
    int value_ = -1;
};
