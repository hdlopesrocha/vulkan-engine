#include "src/core/character/AdiposeCompartmentCatalogue.hpp"

namespace {

AdiposeCompartment compartment(const char* id, const char* display,
                               CharacterRegion region, bool left,
                               float superficial, float deep, float septa,
                               float orientation, float compression,
                               const char* boundaries,
                               std::vector<std::string> fascia) {
    AdiposeCompartment c;
    c.id = id;
    c.displayName = display;
    c.region = region;
    c.left = left;
    c.superficialFactor = superficial;
    c.deepFactor = deep;
    c.septaDensity = septa;
    c.septaOrientationDeg = orientation;
    c.compressionResponse = compression;
    c.boundaries = boundaries;
    c.associatedFascia = std::move(fascia);
    return c;
}

}  // namespace

std::vector<AdiposeCompartment>
AdiposeCompartmentCatalogue::createDefaultHuman() {
    std::vector<AdiposeCompartment> out;
    out.reserve(32);
    // Head and neck.
    out.push_back(compartment("adipose.scalp", "Scalp Subcutaneous Compartment",
        CharacterRegion::Head, false, 0.70f, 0.25f, 0.35f, 15.0f, 0.35f,
        "dermis to galea aponeurotica", {"epicranial_aponeurosis"}));
    out.push_back(compartment("adipose.face_malar", "Malar Fat Compartment",
        CharacterRegion::Face, false, 0.85f, 0.30f, 0.40f, 30.0f, 0.45f,
        "dermis to superficial musculoaponeurotic system", {"temporal_fascia"}));
    out.push_back(compartment("adipose.cheek_buccal", "Buccal Fat Compartment",
        CharacterRegion::Face, false, 1.25f, 0.60f, 0.30f, 55.0f, 0.62f,
        "dermis/masseter to buccinator fascia", {"deep_cervical_fascia_investing"}));
    out.push_back(compartment("adipose.chin", "Chin Subcutaneous Compartment",
        CharacterRegion::Face, false, 0.60f, 0.20f, 0.70f, 80.0f, 0.55f,
        "dermis to mandibular periosteum", {"deep_cervical_fascia_investing"}));
    out.push_back(compartment("adipose.neck_anterior", "Anterior Cervical Adipose",
        CharacterRegion::Neck, false, 0.90f, 0.40f, 0.55f, 65.0f, 0.60f,
        "dermis to investing/pretracheal fascia", {"deep_cervical_fascia_investing", "pretracheal_fascia"}));
    out.push_back(compartment("adipose.neck_posterior", "Posterior Cervical Adipose",
        CharacterRegion::Neck, false, 1.15f, 0.55f, 0.50f, 20.0f, 0.55f,
        "dermis to prevertebral fascia", {"prevertebral_fascia", "nuchal_ligament"}));
    // Thorax and trunk.
    out.push_back(compartment("adipose.breast.left", "Left Mammary Adipose",
        CharacterRegion::Thorax, true, 1.45f, 0.65f, 0.42f, 10.0f, 0.55f,
        "dermis/Cooper retinacula to pectoral fascia", {"pectoral_fascia"}));
    out.push_back(compartment("adipose.breast.right", "Right Mammary Adipose",
        CharacterRegion::Thorax, false, 1.45f, 0.65f, 0.42f, 10.0f, 0.55f,
        "dermis/Cooper retinacula to pectoral fascia", {"pectoral_fascia"}));
    out.push_back(compartment("adipose.anterior_thorax", "Anterior Thoracic Adipose",
        CharacterRegion::Thorax, false, 0.75f, 0.35f, 0.45f, 35.0f, 0.50f,
        "dermis to pectoral fascia", {"pectoral_fascia"}));
    out.push_back(compartment("adipose.posterior_thorax", "Posterior Thoracic Adipose",
        CharacterRegion::Thorax, false, 1.05f, 0.52f, 0.50f, 25.0f, 0.48f,
        "dermis to trapezius/latissimus fascia", {"thoracolumbar_fascia"}));
    out.push_back(compartment("adipose.abdomen", "Anterior Abdominal Adipose",
        CharacterRegion::Abdomen, false, 1.60f, 0.85f, 0.62f, 60.0f, 0.72f,
        "dermis to external oblique aponeurosis/rectus sheath",
        {"external_oblique_aponeurosis", "rectus_sheath"}));
    out.push_back(compartment("adipose.flank.left", "Left Flank Adipose",
        CharacterRegion::Abdomen, true, 1.35f, 0.72f, 0.58f, 45.0f, 0.66f,
        "dermis to oblique aponeurosis/iliac crest", {"external_oblique_aponeurosis", "iliac_fascia"}));
    out.push_back(compartment("adipose.flank.right", "Right Flank Adipose",
        CharacterRegion::Abdomen, false, 1.35f, 0.72f, 0.58f, 45.0f, 0.66f,
        "dermis to oblique aponeurosis/iliac crest", {"external_oblique_aponeurosis", "iliac_fascia"}));
    out.push_back(compartment("adipose.lumbar", "Lumbar Adipose Compartment",
        CharacterRegion::Abdomen, false, 0.85f, 0.42f, 0.48f, 15.0f, 0.55f,
        "dermis to thoracolumbar fascia", {"thoracolumbar_fascia"}));
    // Pelvis and gluteal.
    out.push_back(compartment("adipose.gluteal.left", "Left Gluteal Adipose",
        CharacterRegion::Pelvis, true, 1.55f, 0.78f, 0.68f, 70.0f, 0.80f,
        "dermis to gluteal fascia/iliotibial tract",
        {"gluteal_fascia", "iliotibial_tract"}));
    out.push_back(compartment("adipose.gluteal.right", "Right Gluteal Adipose",
        CharacterRegion::Pelvis, false, 1.55f, 0.78f, 0.68f, 70.0f, 0.80f,
        "dermis to gluteal fascia/iliotibial tract",
        {"gluteal_fascia", "iliotibial_tract"}));
    out.push_back(compartment("adipose.hip", "Hip/Iliac Adipose Compartment",
        CharacterRegion::Pelvis, false, 1.10f, 0.55f, 0.52f, 55.0f, 0.62f,
        "dermis to fascia lata/iliac fascia", {"iliac_fascia", "fascia_lata"}));
    // Limbs.
    const struct LimbSpec { const char* id; const char* display;
        CharacterRegion leftRegion; float sup; float deep; float septa;
        float orient; float comp; const char* boundary; const char* fascia; } limbs[] = {
        {"upperarm", "Upper Arm Adipose", CharacterRegion::LeftUpperArm,
         0.85f, 0.42f, 0.40f, 35.0f, 0.52f,
         "dermis to brachial fascia", "medial_arm_septum"},
        {"forearm", "Forearm Adipose", CharacterRegion::LeftForearm,
         0.62f, 0.30f, 0.38f, 20.0f, 0.48f,
         "dermis to antebrachial fascia", "antebrachial_fascia"},
        {"hand", "Hand Adipose", CharacterRegion::LeftHand,
         0.42f, 0.18f, 0.72f, 85.0f, 0.60f,
         "dermis to palmar/dorsal hand fascia", "palmar_aponeurosis"},
        {"thigh", "Thigh Adipose", CharacterRegion::LeftThigh,
         1.20f, 0.62f, 0.55f, 55.0f, 0.66f,
         "dermis to fascia lata", "fascia_lata"},
        {"knee", "Knee Adipose", CharacterRegion::LeftThigh,
         0.60f, 0.28f, 0.48f, 75.0f, 0.74f,
         "dermis to knee capsule/iliotibial band", "iliotibial_tract"},
        {"lowerleg", "Lower Leg Adipose", CharacterRegion::LeftLowerLeg,
         0.82f, 0.40f, 0.44f, 30.0f, 0.56f,
         "dermis to crural fascia", "crural_fascia"},
        {"ankle", "Ankle Adipose", CharacterRegion::LeftLowerLeg,
         0.55f, 0.22f, 0.50f, 60.0f, 0.68f,
         "dermis to crural fascia/retinacula", "crural_fascia"},
        {"foot", "Foot Adipose", CharacterRegion::LeftFoot,
         0.75f, 0.38f, 0.78f, 90.0f, 0.82f,
         "dermis to dorsal/plantar foot fascia", "plantar_aponeurosis"},
    };
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        for (const LimbSpec& l : limbs) {
            const std::string id = std::string("adipose.") + l.id +
                (left ? ".left" : ".right");
            const std::string display = std::string(l.display) +
                (left ? " Left" : " Right");
            CharacterRegion region = l.leftRegion;
            if (!left) {
                switch (region) {
                    case CharacterRegion::LeftUpperArm: region = CharacterRegion::RightUpperArm; break;
                    case CharacterRegion::LeftForearm: region = CharacterRegion::RightForearm; break;
                    case CharacterRegion::LeftHand: region = CharacterRegion::RightHand; break;
                    case CharacterRegion::LeftThigh: region = CharacterRegion::RightThigh; break;
                    case CharacterRegion::LeftLowerLeg: region = CharacterRegion::RightLowerLeg; break;
                    case CharacterRegion::LeftFoot: region = CharacterRegion::RightFoot; break;
                    default: break;
                }
            }
            out.push_back(compartment(id.c_str(), display.c_str(), region, left,
                l.sup, l.deep, l.septa, l.orient, l.comp, l.boundary,
                {l.fascia}));
        }
    }
    return out;
}

const AdiposeCompartment* AdiposeCompartmentCatalogue::find(
    const std::vector<AdiposeCompartment>& compartments, const char* id) {
    if (!id) return nullptr;
    for (const AdiposeCompartment& c : compartments)
        if (c.id == id) return &c;
    return nullptr;
}

bool AdiposeCompartmentCatalogue::validate(
    const std::vector<AdiposeCompartment>& compartments, std::string* error) {
    if (compartments.empty()) {
        if (error) *error = "adipose compartment catalogue is empty";
        return false;
    }
    for (size_t i = 0; i < compartments.size(); ++i) {
        if (!compartments[i].valid()) {
            if (error) *error = "invalid adipose compartment: " +
                                compartments[i].id;
            return false;
        }
        for (size_t j = i + 1; j < compartments.size(); ++j) {
            if (compartments[i].id == compartments[j].id) {
                if (error) *error = "duplicate adipose compartment id: " +
                                    compartments[i].id;
                return false;
            }
        }
    }
    return true;
}
