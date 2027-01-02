#include "src/core/character/HairDomain.hpp"

#include <cstring>

const char* hairDomainKey(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal: return "scalp.frontal";
        case HairDomain::ScalpTemporal: return "scalp.temporal";
        case HairDomain::ScalpVertex: return "scalp.vertex";
        case HairDomain::ScalpCrown: return "scalp.crown";
        case HairDomain::ScalpOccipital: return "scalp.occipital";
        case HairDomain::Sideburns: return "sideburns";
        case HairDomain::Eyebrows: return "eyebrows";
        case HairDomain::Eyelashes: return "eyelashes";
        case HairDomain::Moustache: return "moustache";
        case HairDomain::Chin: return "chin";
        case HairDomain::Jaw: return "jaw";
        case HairDomain::Cheeks: return "cheeks";
        case HairDomain::Chest: return "chest";
        case HairDomain::Abdomen: return "abdomen";
        case HairDomain::Back: return "back";
        case HairDomain::UpperArms: return "upper-arms";
        case HairDomain::Forearms: return "forearms";
        case HairDomain::Legs: return "legs";
        case HairDomain::DorsalHands: return "dorsal-hands";
        case HairDomain::DorsalFeet: return "dorsal-feet";
        case HairDomain::Count: break;
    }
    return "hair.unknown";
}

const char* hairDomainDisplayName(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal: return "Scalp Frontal";
        case HairDomain::ScalpTemporal: return "Scalp Temporal";
        case HairDomain::ScalpVertex: return "Scalp Vertex";
        case HairDomain::ScalpCrown: return "Scalp Crown";
        case HairDomain::ScalpOccipital: return "Scalp Occipital";
        case HairDomain::Sideburns: return "Sideburns";
        case HairDomain::Eyebrows: return "Eyebrows";
        case HairDomain::Eyelashes: return "Eyelashes";
        case HairDomain::Moustache: return "Moustache";
        case HairDomain::Chin: return "Chin";
        case HairDomain::Jaw: return "Jaw";
        case HairDomain::Cheeks: return "Cheeks";
        case HairDomain::Chest: return "Chest";
        case HairDomain::Abdomen: return "Abdomen";
        case HairDomain::Back: return "Back";
        case HairDomain::UpperArms: return "Upper Arms";
        case HairDomain::Forearms: return "Forearms";
        case HairDomain::Legs: return "Legs";
        case HairDomain::DorsalHands: return "Dorsal Hands";
        case HairDomain::DorsalFeet: return "Dorsal Feet";
        case HairDomain::Count: break;
    }
    return "Unknown";
}

bool hairDomainFromKey(const char* key, HairDomain& out) {
    if (!key) return false;
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain domain = static_cast<HairDomain>(i);
        if (std::strcmp(key, hairDomainKey(domain)) == 0) {
            out = domain;
            return true;
        }
    }
    return false;
}

CharacterRegion hairDomainPrimaryRegion(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal:
        case HairDomain::ScalpTemporal:
        case HairDomain::ScalpVertex:
        case HairDomain::ScalpCrown:
        case HairDomain::ScalpOccipital:
            return CharacterRegion::Head;
        case HairDomain::Sideburns:
            return CharacterRegion::Face;
        case HairDomain::Eyebrows:
            return CharacterRegion::Face;
        case HairDomain::Eyelashes:
            return CharacterRegion::LeftEye;
        case HairDomain::Moustache:
        case HairDomain::Chin:
        case HairDomain::Jaw:
        case HairDomain::Cheeks:
            return CharacterRegion::Face;
        case HairDomain::Chest:
            return CharacterRegion::Thorax;
        case HairDomain::Abdomen:
            return CharacterRegion::Abdomen;
        case HairDomain::Back:
            return CharacterRegion::Thorax;
        case HairDomain::UpperArms:
            return CharacterRegion::LeftUpperArm;
        case HairDomain::Forearms:
            return CharacterRegion::LeftForearm;
        case HairDomain::Legs:
            return CharacterRegion::LeftLowerLeg;
        case HairDomain::DorsalHands:
            return CharacterRegion::LeftHand;
        case HairDomain::DorsalFeet:
            return CharacterRegion::LeftFoot;
        case HairDomain::Count:
            break;
    }
    return CharacterRegion::Head;
}

bool hairDomainIsScalp(HairDomain domain) {
    const uint32_t v = static_cast<uint32_t>(domain);
    return v <= static_cast<uint32_t>(HairDomain::ScalpOccipital);
}

bool hairDomainIsFacial(HairDomain domain) {
    const uint32_t v = static_cast<uint32_t>(domain);
    return v >= static_cast<uint32_t>(HairDomain::Sideburns) &&
           v <= static_cast<uint32_t>(HairDomain::Cheeks);
}

bool hairDomainIsBody(HairDomain domain) {
    const uint32_t v = static_cast<uint32_t>(domain);
    return v >= static_cast<uint32_t>(HairDomain::Chest) &&
           v <= static_cast<uint32_t>(HairDomain::DorsalFeet);
}

bool hairDomainUsesExistingGeometry(HairDomain domain) {
    return domain == HairDomain::Eyebrows || domain == HairDomain::Eyelashes;
}

float hairDomainDefaultTerminalisation(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal:
        case HairDomain::ScalpTemporal:
        case HairDomain::ScalpVertex:
        case HairDomain::ScalpCrown:
        case HairDomain::ScalpOccipital:
            return 1.0f;
        case HairDomain::Sideburns:
        case HairDomain::Eyebrows:
        case HairDomain::Eyelashes:
        case HairDomain::Moustache:
        case HairDomain::Chin:
        case HairDomain::Jaw:
            return 0.95f;
        case HairDomain::Cheeks:
            return 0.42f;
        case HairDomain::Chest:
        case HairDomain::Abdomen:
        case HairDomain::Back:
        case HairDomain::UpperArms:
        case HairDomain::Forearms:
        case HairDomain::Legs:
            return 0.68f;
        case HairDomain::DorsalHands:
        case HairDomain::DorsalFeet:
            return 0.45f;
        case HairDomain::Count:
            break;
    }
    return 0.6f;
}
