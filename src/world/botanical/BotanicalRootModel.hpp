#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalRootModel : std::uint8_t {
    Generic = 0,
    CorkOakExtensiveLateral,
    HolmOakDualDepth,
    OliveIrregularExposed,
    StonePineLateralDeeper,
    MaritimePineSoilAdaptive,
    WhiteWillowMoistureSeeking,
    BlackPoplarLateralMoisture,
    Count
};

inline constexpr std::size_t kBotanicalRootModelCount =
    static_cast<std::size_t>(BotanicalRootModel::Count);

const char* botanicalRootModelName(BotanicalRootModel model);
const char* botanicalRootModelKey(BotanicalRootModel model);
bool botanicalRootModelFromKey(const char* key, BotanicalRootModel& out);
