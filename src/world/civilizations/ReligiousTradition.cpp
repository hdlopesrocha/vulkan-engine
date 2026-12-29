#include "src/world/civilizations/ReligiousTradition.hpp"
const char* religiousTraditionName(ReligiousTradition t) {
    switch (t) {
        case ReligiousTradition::Catholic: return "catholic";
        case ReligiousTradition::Orthodox: return "orthodox";
        case ReligiousTradition::Protestant: return "protestant";
        case ReligiousTradition::Islamic: return "islamic";
        case ReligiousTradition::Jewish: return "jewish";
        default: return "other";
    }
}
ReligiousTradition religiousTraditionFromName(const std::string& s) {
    if (s == "orthodox") return ReligiousTradition::Orthodox;
    if (s == "protestant") return ReligiousTradition::Protestant;
    if (s == "islamic" || s == "muslim") return ReligiousTradition::Islamic;
    if (s == "jewish" || s == "synagogue") return ReligiousTradition::Jewish;
    if (s == "other") return ReligiousTradition::Other;
    return ReligiousTradition::Catholic;
}
