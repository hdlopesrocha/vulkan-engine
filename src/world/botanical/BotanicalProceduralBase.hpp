#pragma once

#include <string>

// Strongly typed index in the procedural material catalogue domain. It can
// only be constructed through fromIndex(), which validates the index against
// ProceduralTextureCatalog. It is not interchangeable with a legacy loaded
// image layer even when both carry the same integer.
class BotanicalProceduralBase {
public:
    BotanicalProceduralBase() = default;

    static bool fromIndex(int index, BotanicalProceduralBase& out,
                          std::string* error = nullptr);

    int index() const { return value_; }
    bool valid() const { return value_ >= 0; }
    friend bool operator==(const BotanicalProceduralBase&,
                           const BotanicalProceduralBase&) = default;

private:
    explicit BotanicalProceduralBase(int index) : value_(index) {}
    int value_ = -1;
};
