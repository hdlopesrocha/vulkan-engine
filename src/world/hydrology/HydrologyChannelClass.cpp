#include "src/world/hydrology/HydrologyChannelClass.hpp"

const char* hydrologyChannelClassName(HydrologyChannelClass value) {
    switch (value) {
        case HydrologyChannelClass::HeadwaterStream: return "Headwater Stream";
        case HydrologyChannelClass::Stream: return "Stream";
        case HydrologyChannelClass::Tributary: return "Tributary";
        case HydrologyChannelClass::River: return "River";
        case HydrologyChannelClass::MainRiver: return "Main River";
        case HydrologyChannelClass::Distributary: return "Distributary";
        case HydrologyChannelClass::Count:
        default: return "Headwater Stream";
    }
}
