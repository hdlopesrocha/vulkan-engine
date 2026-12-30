#include "src/core/character/SkinAppendageCatalogue.hpp"

namespace {

SkinAppendage entry(const char* id, const char* display, SkinAppendageType type,
                    CharacterRegion region, bool left, float density,
                    float depth, float size, float orientation,
                    bool hairBearing, const char* description) {
    SkinAppendage a;
    a.id = id;
    a.displayName = display;
    a.type = type;
    a.region = region;
    a.left = left;
    a.densityPerCm2 = density;
    a.depthMm = depth;
    a.sizeMm = size;
    a.orientationDeg = orientation;
    a.hairBearing = hairBearing;
    a.description = description;
    return a;
}

}  // namespace

std::vector<SkinAppendage> SkinAppendageCatalogue::createDefaultHuman() {
    std::vector<SkinAppendage> out;
    out.reserve(44);
    // Hair follicles: regional density varies from dense scalp to sparse limbs
    // and hairless palms/soles.
    const struct HairSpec { const char* id; const char* display;
        CharacterRegion region; float density; float depth; float size;
        float orientation; const char* description; } hairs[] = {
        {"scalp", "Scalp Hair Follicles", CharacterRegion::Head,
         180.0f, 3.8f, 0.75f, 35.0f,
         "terminal hair follicles angled over the galea aponeurotica"},
        {"eyebrow", "Eyebrow Hair Follicles", CharacterRegion::Face,
         130.0f, 1.6f, 0.35f, 15.0f,
         "short angled brow follicles along the supraorbital ridge"},
        {"eyelash", "Eyelash Follicles", CharacterRegion::LeftEye,
         120.0f, 1.2f, 0.20f, 70.0f,
         "short eyelid margin cilia follicles"},
        {"beard", "Beard Hair Follicles", CharacterRegion::Face,
         95.0f, 2.6f, 0.50f, 55.0f,
         "terminal beard follicles over mandible and upper lip"},
        {"axilla", "Axillary Hair Follicles", CharacterRegion::Thorax,
         38.0f, 2.8f, 0.45f, 60.0f,
         "axillary terminal follicles associated with apocrine glands"},
        {"trunk", "Trunk Vellus Hair Follicles", CharacterRegion::Thorax,
         24.0f, 1.5f, 0.18f, 40.0f,
         "sparse angled vellus follicles over chest/back"},
        {"abdomen", "Abdominal Hair Follicles", CharacterRegion::Abdomen,
         18.0f, 1.6f, 0.20f, 35.0f,
         "midline-oriented abdominal vellus/terminal follicles"},
        {"upper_arm", "Upper Arm Hair Follicles", CharacterRegion::LeftUpperArm,
         15.0f, 1.5f, 0.16f, 40.0f,
         "sparse limb vellus follicles"},
        {"forearm", "Forearm Hair Follicles", CharacterRegion::LeftForearm,
         16.0f, 1.4f, 0.18f, 25.0f,
         "angled forearm vellus follicles"},
        {"thigh", "Thigh Hair Follicles", CharacterRegion::LeftThigh,
         11.0f, 1.6f, 0.17f, 45.0f,
         "sparse thigh vellus follicles"},
        {"lower_leg", "Lower Leg Hair Follicles", CharacterRegion::LeftLowerLeg,
         10.0f, 1.5f, 0.17f, 35.0f,
         "sparse lower leg vellus follicles"},
        {"hand_dorsal", "Dorsal Hand Vellus Follicles", CharacterRegion::LeftHand,
         4.0f, 1.2f, 0.12f, 30.0f,
         "sparse dorsal hand vellus follicles; palmar surface hairless"},
        {"foot_dorsal", "Dorsal Foot Vellus Follicles", CharacterRegion::LeftFoot,
         3.0f, 1.2f, 0.12f, 25.0f,
         "sparse dorsal foot vellus follicles; plantar surface hairless"},
    };
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        for (const HairSpec& h : hairs) {
            CharacterRegion region = h.region;
            if (!left) {
                switch (region) {
                    case CharacterRegion::LeftEye: region = CharacterRegion::RightEye; break;
                    case CharacterRegion::LeftUpperArm: region = CharacterRegion::RightUpperArm; break;
                    case CharacterRegion::LeftForearm: region = CharacterRegion::RightForearm; break;
                    case CharacterRegion::LeftThigh: region = CharacterRegion::RightThigh; break;
                    case CharacterRegion::LeftLowerLeg: region = CharacterRegion::RightLowerLeg; break;
                    case CharacterRegion::LeftHand: region = CharacterRegion::RightHand; break;
                    case CharacterRegion::LeftFoot: region = CharacterRegion::RightFoot; break;
                    default: break;
                }
            }
            const bool paired = std::string(h.id) == "eyebrow" ||
                region == CharacterRegion::LeftEye ||
                region == CharacterRegion::RightEye ||
                region == CharacterRegion::LeftUpperArm ||
                region == CharacterRegion::RightUpperArm ||
                region == CharacterRegion::LeftForearm ||
                region == CharacterRegion::RightForearm ||
                region == CharacterRegion::LeftThigh ||
                region == CharacterRegion::RightThigh ||
                region == CharacterRegion::LeftLowerLeg ||
                region == CharacterRegion::RightLowerLeg ||
                region == CharacterRegion::LeftHand ||
                region == CharacterRegion::RightHand ||
                region == CharacterRegion::LeftFoot ||
                region == CharacterRegion::RightFoot;
            if (!left && !paired)
                continue;
            const std::string id = std::string("appendage.hair.") + h.id +
                (paired ? (left ? ".left" : ".right") : ".midline");
            const std::string display = std::string(h.display) +
                (paired ? (left ? " Left" : " Right") : "");
            out.push_back(entry(id.c_str(), display.c_str(),
                SkinAppendageType::HairFollicle, region, left,
                h.density, h.depth, h.size, h.orientation, true,
                h.description));
        }
    }

    // Sebaceous glands: face/scalp/upper trunk high density, palms/soles none.
    const struct GlandSpec { const char* id; const char* display;
        SkinAppendageType type; CharacterRegion region; float density;
        float depth; float size; float orientation; bool hair; const char* desc; }
    glands[] = {
        {"appendage.sebaceous.face", "Facial Sebaceous Glands",
         SkinAppendageType::SebaceousGland, CharacterRegion::Face,
         95.0f, 0.85f, 0.35f, 0.0f, true,
         "sebaceous lobules draining into facial hair follicles"},
        {"appendage.sebaceous.scalp", "Scalp Sebaceous Glands",
         SkinAppendageType::SebaceousGland, CharacterRegion::Head,
         115.0f, 1.20f, 0.40f, 0.0f, true,
         "sebaceous glands associated with scalp terminal follicles"},
        {"appendage.sebaceous.thorax", "Thoracic Sebaceous Glands",
         SkinAppendageType::SebaceousGland, CharacterRegion::Thorax,
         28.0f, 0.90f, 0.28f, 0.0f, true,
         "moderate sebaceous density over presternal and upper back skin"},
        {"appendage.eccrine.forehead", "Forehead Eccrine Glands",
         SkinAppendageType::EccrineSweatGland, CharacterRegion::Face,
         290.0f, 1.40f, 0.16f, 0.0f, false,
         "high forehead eccrine density for thermoregulation"},
        {"appendage.eccrine.palm", "Palmar Eccrine Glands",
         SkinAppendageType::EccrineSweatGland, CharacterRegion::LeftHand,
         620.0f, 1.80f, 0.15f, 0.0f, false,
         "very high hairless palmar eccrine density"},
        {"appendage.eccrine.sole", "Plantar Eccrine Glands",
         SkinAppendageType::EccrineSweatGland, CharacterRegion::LeftFoot,
         540.0f, 1.90f, 0.16f, 0.0f, false,
         "very high hairless plantar eccrine density"},
        {"appendage.eccrine.trunk", "Trunk Eccrine Glands",
         SkinAppendageType::EccrineSweatGland, CharacterRegion::Abdomen,
         140.0f, 1.30f, 0.14f, 0.0f, false,
         "moderate trunk eccrine density"},
        {"appendage.eccrine.limb", "Limb Eccrine Glands",
         SkinAppendageType::EccrineSweatGland, CharacterRegion::LeftForearm,
         160.0f, 1.25f, 0.14f, 0.0f, false,
         "limb eccrine density"},
        {"appendage.apocrine.axilla", "Axillary Apocrine Glands",
         SkinAppendageType::ApocrineSweatGland, CharacterRegion::Thorax,
         45.0f, 2.20f, 0.45f, 0.0f, false,
         "apocrine glands opening into axillary hair follicles"},
        {"appendage.apocrine.inguinal", "Inguinal Apocrine Glands",
         SkinAppendageType::ApocrineSweatGland, CharacterRegion::Pelvis,
         22.0f, 2.10f, 0.42f, 0.0f, false,
         "inguinal/perineal apocrine gland field"},
    };
    for (const GlandSpec& g : glands) {
        if (g.region == CharacterRegion::LeftHand ||
            g.region == CharacterRegion::LeftFoot ||
            g.region == CharacterRegion::LeftForearm) {
            const bool leftRegion = g.region == CharacterRegion::LeftHand ||
                g.region == CharacterRegion::LeftFoot ||
                g.region == CharacterRegion::LeftForearm;
            const CharacterRegion rightRegion =
                g.region == CharacterRegion::LeftHand ? CharacterRegion::RightHand
                : g.region == CharacterRegion::LeftFoot ? CharacterRegion::RightFoot
                : CharacterRegion::RightForearm;
            for (int side = 0; side < 2; ++side) {
                const bool left = side == 0;
                const std::string id = std::string(g.id) +
                    (left ? ".left" : ".right");
                const std::string display = std::string(g.display) +
                    (left ? " Left" : " Right");
                out.push_back(entry(id.c_str(), display.c_str(), g.type,
                    left ? g.region : rightRegion, left, g.density, g.depth,
                    g.size, g.orientation, g.hair, g.desc));
            }
            (void)leftRegion;
        } else {
            out.push_back(entry(g.id, g.display, g.type, g.region, false,
                g.density, g.depth, g.size, g.orientation, g.hair, g.desc));
        }
    }
    // Nail beds/folds (digits 1-5 each hand/foot; representative regional
    // descriptors plus per-digit frames supplied by nails).
    out.push_back(entry("appendage.nailbed.hand.left", "Left Hand Nail Beds",
        SkinAppendageType::NailBed, CharacterRegion::LeftHand, true,
        0.0f, 1.50f, 10.0f, 0.0f, false,
        "specialized nail bed epidermis under the five fingernail plates"));
    out.push_back(entry("appendage.nailbed.hand.right", "Right Hand Nail Beds",
        SkinAppendageType::NailBed, CharacterRegion::RightHand, false,
        0.0f, 1.50f, 10.0f, 0.0f, false,
        "specialized nail bed epidermis under the five fingernail plates"));
    out.push_back(entry("appendage.nailbed.foot.left", "Left Foot Nail Beds",
        SkinAppendageType::NailBed, CharacterRegion::LeftFoot, true,
        0.0f, 1.70f, 11.0f, 0.0f, false,
        "specialized thick nail bed under the five toenail plates"));
    out.push_back(entry("appendage.nailbed.foot.right", "Right Foot Nail Beds",
        SkinAppendageType::NailBed, CharacterRegion::RightFoot, false,
        0.0f, 1.70f, 11.0f, 0.0f, false,
        "specialized thick nail bed under the five toenail plates"));
    out.push_back(entry("appendage.nailfold.hand.left", "Left Hand Nail Folds",
        SkinAppendageType::NailFold, CharacterRegion::LeftHand, true,
        0.0f, 1.20f, 8.0f, 0.0f, false,
        "proximal/lateral nail fold and cuticle seal"));
    out.push_back(entry("appendage.nailfold.hand.right", "Right Hand Nail Folds",
        SkinAppendageType::NailFold, CharacterRegion::RightHand, false,
        0.0f, 1.20f, 8.0f, 0.0f, false,
        "proximal/lateral nail fold and cuticle seal"));
    out.push_back(entry("appendage.nailfold.foot.left", "Left Foot Nail Folds",
        SkinAppendageType::NailFold, CharacterRegion::LeftFoot, true,
        0.0f, 1.35f, 9.0f, 0.0f, false,
        "toenail proximal/lateral fold and cuticle seal"));
    out.push_back(entry("appendage.nailfold.foot.right", "Right Foot Nail Folds",
        SkinAppendageType::NailFold, CharacterRegion::RightFoot, false,
        0.0f, 1.35f, 9.0f, 0.0f, false,
        "toenail proximal/lateral fold and cuticle seal"));
    return out;
}

const SkinAppendage* SkinAppendageCatalogue::find(
    const std::vector<SkinAppendage>& appendages, const char* id) {
    if (!id) return nullptr;
    for (const SkinAppendage& a : appendages)
        if (a.id == id) return &a;
    return nullptr;
}

bool SkinAppendageCatalogue::validate(
    const std::vector<SkinAppendage>& appendages, std::string* error) {
    if (appendages.empty()) {
        if (error) *error = "skin appendage catalogue is empty";
        return false;
    }
    for (size_t i = 0; i < appendages.size(); ++i) {
        if (!appendages[i].valid()) {
            if (error) *error = "invalid skin appendage: " + appendages[i].id;
            return false;
        }
        for (size_t j = i + 1; j < appendages.size(); ++j) {
            if (appendages[i].id == appendages[j].id) {
                if (error) *error = "duplicate skin appendage id: " +
                                    appendages[i].id;
                return false;
            }
        }
    }
    return true;
}
