#include "src/core/character/AnatomicalPassageCatalogue.hpp"

namespace {

AnatomicalPassage passage(const char* id, const char* display,
                          CharacterRegion region, const glm::vec3& center,
                          const glm::vec3& axis, float radius, float length,
                          const char* boundaries,
                          std::vector<std::string> passing) {
    AnatomicalPassage p;
    p.id = id;
    p.displayName = display;
    p.region = region;
    p.center = center;
    p.axis = glm::normalize(axis);
    p.radius = radius;
    p.length = length;
    p.boundaries = boundaries;
    p.passingStructures = std::move(passing);
    return p;
}

}  // namespace

std::vector<AnatomicalPassage>
AnatomicalPassageCatalogue::createDefaultHuman() {
    std::vector<AnatomicalPassage> out;
    out.reserve(12);
    out.push_back(passage(
        "passage.carpal_tunnel", "Carpal Tunnel", CharacterRegion::LeftHand,
        {0.205f, 0.936f, 0.010f}, {0.0f, -1.0f, 0.0f}, 0.016f, 0.032f,
        "carpal arch and flexor retinaculum",
        {"flexor_digitorum_superficialis tendon",
         "flexor_digitorum_profundus tendon",
         "flexor_pollicis_longus tendon", "median nerve (future)",
         "flexor carpi radialis tendon"}));
    out.push_back(passage(
        "passage.cubital_tunnel", "Cubital Tunnel", CharacterRegion::LeftForearm,
        {0.188f, 1.202f, -0.010f}, {0.0f, -1.0f, 0.0f}, 0.007f, 0.040f,
        "medial epicondyle, olecranon and cubital tunnel retinaculum",
        {"ulnar nerve (future)", "ulnar collateral ligament"}));
    out.push_back(passage(
        "passage.flexor_retinaculum", "Flexor Retinacular Passage",
        CharacterRegion::LeftHand, {0.205f, 0.946f, 0.015f},
        {1.0f, 0.0f, 0.0f}, 0.021f, 0.020f,
        "scaphoid tubercle, pisiform and flexor retinaculum",
        {"flexor tendons", "median nerve (future)"}));
    out.push_back(passage(
        "passage.extensor_retinaculum", "Extensor Retinacular Passage",
        CharacterRegion::LeftHand, {0.205f, 0.946f, -0.014f},
        {1.0f, 0.0f, 0.0f}, 0.019f, 0.020f,
        "dorsal radius/ulna and extensor retinaculum",
        {"extensor digitorum tendons", "extensor carpi radialis tendons",
         "extensor carpi ulnaris tendon"}));
    out.push_back(passage(
        "passage.axillary", "Axillary Passage", CharacterRegion::LeftUpperArm,
        {0.155f, 1.425f, 0.020f}, {0.0f, -1.0f, 0.0f}, 0.030f, 0.080f,
        "pectoralis minor, subscapularis, latissimus dorsi and axillary fascia",
        {"axillary artery/vein (future)", "brachial plexus (future)",
         "biceps short head tendon"}));
    out.push_back(passage(
        "passage.inguinal_canal", "Inguinal Canal", CharacterRegion::Pelvis,
        {0.065f, 0.950f, 0.032f}, {0.65f, -0.75f, 0.10f}, 0.011f, 0.070f,
        "inguinal ligament, transversalis fascia and conjoint tendon",
        {"spermatic cord / round ligament (future)"}));
    out.push_back(passage(
        "passage.femoral_triangle", "Femoral Triangle",
        CharacterRegion::LeftThigh, {0.070f, 0.930f, 0.025f},
        {0.0f, -1.0f, 0.0f}, 0.024f, 0.065f,
        "inguinal ligament, sartorius and adductor longus",
        {"femoral nerve/artery/vein (future)", "iliopsoas tendon"}));
    out.push_back(passage(
        "passage.adductor_canal", "Adductor Canal",
        CharacterRegion::LeftThigh, {0.055f, 0.815f, 0.010f},
        {0.0f, -1.0f, 0.0f}, 0.011f, 0.100f,
        "vastus medialis, adductor longus/magnus and sartorius",
        {"femoral vessels (future)", "saphenous nerve (future)",
         "adductor magnus tendon"}));
    out.push_back(passage(
        "passage.popliteal_fossa", "Popliteal Fossa",
        CharacterRegion::LeftLowerLeg, {0.090f, 0.505f, -0.032f},
        {0.0f, -1.0f, 0.0f}, 0.021f, 0.075f,
        "biceps femoris, semimembranosus, medial/lateral gastrocnemius heads",
        {"popliteal vessels (future)", "tibial nerve (future)",
         "plantaris tendon"}));
    out.push_back(passage(
        "passage.tarsal_tunnel", "Tarsal Tunnel",
        CharacterRegion::LeftFoot, {0.088f, 0.068f, -0.020f},
        {0.0f, -1.0f, 0.0f}, 0.011f, 0.036f,
        "medial malleolus, calcaneus and flexor retinaculum",
        {"tibialis posterior tendon", "flexor digitorum longus tendon",
         "flexor hallucis longus tendon", "tibial nerve (future)"}));
    out.push_back(passage(
        "passage.plantar_passages", "Plantar Tendon Passages",
        CharacterRegion::LeftFoot, {0.095f, 0.030f, 0.022f},
        {0.0f, 0.0f, 1.0f}, 0.017f, 0.085f,
        "plantar aponeurosis, long/short plantar ligaments and intrinsic muscles",
        {"flexor digitorum longus tendons", "flexor hallucis longus tendon",
         "plantar neurovascular bundles (future)"}));
    return out;
}

const AnatomicalPassage* AnatomicalPassageCatalogue::find(
    const std::vector<AnatomicalPassage>& passages, const char* id) {
    if (!id) return nullptr;
    for (const AnatomicalPassage& p : passages)
        if (p.id == id) return &p;
    return nullptr;
}

bool AnatomicalPassageCatalogue::validate(
    const std::vector<AnatomicalPassage>& passages, std::string* error) {
    if (passages.empty()) {
        if (error) *error = "passage catalogue is empty";
        return false;
    }
    for (size_t i = 0; i < passages.size(); ++i) {
        if (!passages[i].valid()) {
            if (error) *error = "invalid anatomical passage: " + passages[i].id;
            return false;
        }
        for (size_t j = i + 1; j < passages.size(); ++j) {
            if (passages[i].id == passages[j].id) {
                if (error) *error = "duplicate passage id: " + passages[i].id;
                return false;
            }
        }
    }
    return true;
}
