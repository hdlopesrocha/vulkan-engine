#pragma once

#include <cstddef>
#include <cstdint>

enum class BotanicalFlowerModel : std::uint8_t {
    None = 0,
    FivePetal,
    BellHanging,
    SmallCluster,
    Catkin,
    Syconium,
    TinyGreenish,
    SpinyCluster,
    Count
};

inline constexpr std::size_t kBotanicalFlowerModelCount =
    static_cast<std::size_t>(BotanicalFlowerModel::Count);

const char* botanicalFlowerModelName(BotanicalFlowerModel model);
const char* botanicalFlowerModelKey(BotanicalFlowerModel model);
bool botanicalFlowerModelFromKey(const char* key, BotanicalFlowerModel& out);
