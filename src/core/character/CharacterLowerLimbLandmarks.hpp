#pragma once

#include <array>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"

// Task 09 named, deterministic rest-space landmarks for the complete
// bilateral lower limbs and feet. Coordinates use the calibrated character
// rest space of the supplied CharacterSkeleton in metres: +X anatomical left,
// +Y superior, +Z anterior. The femoral head centre and radius and the
// acetabular relationship are inherited unchanged from Task 07
// CharacterPelvicGirdleLandmarks so the established pelvic geometry and
// gluteal/hip landmarks stay authoritative.
class CharacterLowerLimbLandmarks {
public:
    struct Digit {
        bool hallux = false;
        CharacterBoneId metatarsal = CharacterBoneId::Root;
        CharacterBoneId proximal = CharacterBoneId::Root;
        CharacterBoneId middle = CharacterBoneId::Root;
        CharacterBoneId distal = CharacterBoneId::Root;
        glm::vec3 tmt{0.0f};   // tarsometatarsal joint / metatarsal base
        glm::vec3 mtp{0.0f};   // metatarsophalangeal joint / metatarsal head
        glm::vec3 pip{0.0f};   // hallux IP or lesser toe PIP
        glm::vec3 dip{0.0f};   // lesser toe DIP (hallux = distal phalanx base)
        glm::vec3 toeTip{0.0f};
        glm::vec3 axis{0.0f, 0.0f, 1.0f};
        glm::vec3 metatarsalBaseCenter{0.0f};
        glm::vec3 metatarsalShaftCenter{0.0f};
        glm::vec3 metatarsalHeadCenter{0.0f};
        glm::vec3 proximalBaseCenter{0.0f};
        glm::vec3 proximalHeadCenter{0.0f};
        glm::vec3 middleBaseCenter{0.0f};
        glm::vec3 middleHeadCenter{0.0f};
        glm::vec3 distalBaseCenter{0.0f};
        glm::vec3 distalHeadCenter{0.0f};
        float totalLength = 0.0f;
    };

    struct Side {
        bool left = true;
        int side = 1;       // +1 left, -1 right
        float sx = 1.0f;    // lateral direction sign (+1 left, -1 right)

        CharacterBoneId femur = CharacterBoneId::LeftFemur;
        CharacterBoneId patella = CharacterBoneId::LeftPatella;
        CharacterBoneId tibia = CharacterBoneId::LeftTibia;
        CharacterBoneId fibula = CharacterBoneId::LeftFibula;
        std::array<CharacterBoneId, 7> tarsals{};
        std::array<CharacterBoneId, 5> metatarsals{};
        std::array<Digit, 5> digits{};

        // ── Hip / femur ────────────────────────────────────────────────
        glm::vec3 hipJoint{0.0f};
        glm::vec3 femoralHeadCenter{0.0f};
        float femoralHeadRadius = 0.0228f;
        glm::vec3 femoralHeadFovea{0.0f};
        glm::vec3 femoralNeckAxis{0.0f, 1.0f, 0.0f};
        glm::vec3 femoralNeckMid{0.0f};
        float neckInclinationDeg = 125.0f;
        float neckAnteversionDeg = 15.0f;
        glm::vec3 greaterTrochanter{0.0f};
        glm::vec3 greaterTrochanterTip{0.0f};
        glm::vec3 lesserTrochanter{0.0f};
        glm::vec3 intertrochantericLineStart{0.0f};
        glm::vec3 intertrochantericLineEnd{0.0f};
        glm::vec3 intertrochantericCrestStart{0.0f};
        glm::vec3 intertrochantericCrestEnd{0.0f};
        glm::vec3 trochantericFossa{0.0f};
        glm::vec3 pectinealLineMid{0.0f};
        glm::vec3 glutealTuberosity{0.0f};
        glm::vec3 lineaAsperaTop{0.0f};
        glm::vec3 lineaAsperaMid{0.0f};
        glm::vec3 lineaAsperaBottom{0.0f};
        std::array<glm::vec3, 5> femoralShaft{};
        glm::vec3 anteriorShaftMid{0.0f};
        glm::vec3 medialShaftMid{0.0f};
        glm::vec3 lateralShaftMid{0.0f};
        glm::vec3 distalMetaphysis{0.0f};
        glm::vec3 medialCondyle{0.0f};
        glm::vec3 lateralCondyle{0.0f};
        glm::vec3 medialEpicondyle{0.0f};
        glm::vec3 lateralEpicondyle{0.0f};
        glm::vec3 patellarSurface{0.0f};
        glm::vec3 trochlearGroove{0.0f};
        glm::vec3 intercondylarFossa{0.0f};
        glm::vec3 adductorTubercle{0.0f};
        glm::vec3 hipCapsuleCenter{0.0f};
        glm::vec3 acetabularLabrumCenter{0.0f};

        // ── Patella / knee ────────────────────────────────────────────
        glm::vec3 patellaCenter{0.0f};
        glm::vec3 patellaBase{0.0f};
        glm::vec3 patellaApex{0.0f};
        glm::vec3 patellaAnterior{0.0f};
        glm::vec3 patellaPosterior{0.0f};
        glm::vec3 patellaMedialFacet{0.0f};
        glm::vec3 patellaLateralFacet{0.0f};
        glm::vec3 patellaCartilage{0.0f};
        glm::vec3 kneeCenter{0.0f};
        glm::vec3 tibiofemoralCenter{0.0f};
        glm::vec3 patellofemoralCenter{0.0f};
        glm::vec3 medialCompartmentCenter{0.0f};
        glm::vec3 lateralCompartmentCenter{0.0f};
        glm::vec3 medialMeniscusCenter{0.0f};
        glm::vec3 lateralMeniscusCenter{0.0f};
        glm::vec3 medialMeniscusAnteriorRoot{0.0f};
        glm::vec3 medialMeniscusPosteriorRoot{0.0f};
        glm::vec3 lateralMeniscusAnteriorRoot{0.0f};
        glm::vec3 lateralMeniscusPosteriorRoot{0.0f};
        glm::vec3 aclOrigin{0.0f};
        glm::vec3 aclInsertion{0.0f};
        glm::vec3 pclOrigin{0.0f};
        glm::vec3 pclInsertion{0.0f};
        glm::vec3 mclOrigin{0.0f};
        glm::vec3 mclInsertion{0.0f};
        glm::vec3 lclOrigin{0.0f};
        glm::vec3 lclInsertion{0.0f};
        glm::vec3 patellarLigamentOrigin{0.0f};
        glm::vec3 patellarLigamentInsertion{0.0f};
        glm::vec3 quadricepsTendonPoint{0.0f};
        glm::vec3 medialRetinaculumStart{0.0f};
        glm::vec3 medialRetinaculumEnd{0.0f};
        glm::vec3 lateralRetinaculumStart{0.0f};
        glm::vec3 lateralRetinaculumEnd{0.0f};
        glm::vec3 kneeCapsuleCenter{0.0f};

        // ── Tibia / fibula ────────────────────────────────────────────
        glm::vec3 tibialPlateauCenter{0.0f};
        glm::vec3 medialTibialCondyle{0.0f};
        glm::vec3 lateralTibialCondyle{0.0f};
        glm::vec3 intercondylarEminence{0.0f};
        glm::vec3 medialIntercondylarTubercle{0.0f};
        glm::vec3 lateralIntercondylarTubercle{0.0f};
        glm::vec3 anteriorIntercondylarRegion{0.0f};
        glm::vec3 posteriorIntercondylarRegion{0.0f};
        glm::vec3 tibialTuberosity{0.0f};
        glm::vec3 anteriorCrestTop{0.0f};
        glm::vec3 anteriorCrestMid{0.0f};
        glm::vec3 anteriorCrestBottom{0.0f};
        glm::vec3 medialTibialSurface{0.0f};
        glm::vec3 posteriorTibialShaft{0.0f};
        glm::vec3 solealLineStart{0.0f};
        glm::vec3 solealLineEnd{0.0f};
        std::array<glm::vec3, 5> tibialShaft{};
        glm::vec3 distalTibialMetaphysis{0.0f};
        glm::vec3 medialMalleolus{0.0f};
        glm::vec3 medialMalleolusTip{0.0f};
        glm::vec3 tibialPlafond{0.0f};
        glm::vec3 tibialDistalArticular{0.0f};
        glm::vec3 proximalTibiofibularJoint{0.0f};
        glm::vec3 fibularHead{0.0f};
        glm::vec3 fibularApex{0.0f};
        glm::vec3 fibularNeck{0.0f};
        std::array<glm::vec3, 5> fibularShaft{};
        glm::vec3 fibularInterosseousBorder{0.0f};
        glm::vec3 distalFibula{0.0f};
        glm::vec3 lateralMalleolus{0.0f};
        glm::vec3 lateralMalleolusTip{0.0f};
        glm::vec3 distalTibiofibularSyndesmosis{0.0f};
        glm::vec3 interosseousMembraneMid{0.0f};
        glm::vec3 interosseousMembraneDistal{0.0f};

        // ── Ankle / tarsals ───────────────────────────────────────────
        glm::vec3 ankleCenter{0.0f};
        glm::vec3 talocruralCenter{0.0f};
        glm::vec3 subtalarCenter{0.0f};
        glm::vec3 talonavicularCenter{0.0f};
        glm::vec3 calcaneocuboidCenter{0.0f};
        glm::vec3 transverseTarsalCenter{0.0f};
        std::array<glm::vec3, 7> tarsalCenters{}; // talus..lateral cuneiform
        glm::vec3 talusBody{0.0f};
        glm::vec3 talusHead{0.0f};
        glm::vec3 talusNeck{0.0f};
        glm::vec3 talusTrochlea{0.0f};
        glm::vec3 talusTrochleaMedial{0.0f};
        glm::vec3 talusTrochleaLateral{0.0f};
        glm::vec3 talusPosteriorFacet{0.0f};
        glm::vec3 talusAnteriorFacet{0.0f};
        glm::vec3 talusCalcanealFacet{0.0f};
        glm::vec3 calcaneusBody{0.0f};
        glm::vec3 calcanealTuberosity{0.0f};
        glm::vec3 calcanealTuberosityMedial{0.0f};
        glm::vec3 calcanealTuberosityLateral{0.0f};
        glm::vec3 sustentaculumTali{0.0f};
        glm::vec3 calcanealPosteriorFacet{0.0f};
        glm::vec3 calcanealMiddleFacet{0.0f};
        glm::vec3 calcanealAnteriorFacet{0.0f};
        glm::vec3 calcanealCuboidFacet{0.0f};
        glm::vec3 navicularBody{0.0f};
        glm::vec3 navicularTuberosity{0.0f};
        glm::vec3 navicularProximalFacet{0.0f};
        glm::vec3 navicularDistalFacet{0.0f};
        glm::vec3 cuboidBody{0.0f};
        glm::vec3 cuboidTuberosity{0.0f};
        glm::vec3 cuboidPlantarRidge{0.0f};
        glm::vec3 cuboidMetatarsalFacet{0.0f};
        glm::vec3 medialCuneiformBody{0.0f};
        glm::vec3 medialCuneiformDistalFacet{0.0f};
        glm::vec3 intermediateCuneiformBody{0.0f};
        glm::vec3 intermediateCuneiformDistalFacet{0.0f};
        glm::vec3 lateralCuneiformBody{0.0f};
        glm::vec3 lateralCuneiformDistalFacet{0.0f};

        // ── Foot architecture ─────────────────────────────────────────
        std::array<glm::vec3, 5> tmtCenters{};
        std::array<glm::vec3, 5> mtpCenters{};
        std::array<glm::vec3, 5> pipCenters{};
        std::array<glm::vec3, 5> dipCenters{};
        std::array<glm::vec3, 5> toeTips{};
        std::array<glm::vec3, 5> ballContacts{};
        std::array<glm::vec3, 5> metatarsalBases{};
        std::array<glm::vec3, 5> metatarsalShaftCenters{};
        std::array<glm::vec3, 5> metatarsalHeads{};
        glm::vec3 fifthMetatarsalTuberosity{0.0f};
        glm::vec3 halluxSesamoidMedial{0.0f};
        glm::vec3 halluxSesamoidLateral{0.0f};
        glm::vec3 lisfrancJointCenter{0.0f};
        glm::vec3 plantarFootCenter{0.0f};
        glm::vec3 dorsalFootCenter{0.0f};
        glm::vec3 heelContact{0.0f};
        glm::vec3 footCenter{0.0f};
        glm::vec3 medialArchStart{0.0f};
        glm::vec3 medialArchApex{0.0f};
        glm::vec3 medialArchEnd{0.0f};
        glm::vec3 lateralArchStart{0.0f};
        glm::vec3 lateralArchApex{0.0f};
        glm::vec3 lateralArchEnd{0.0f};
        glm::vec3 transverseArchApex{0.0f};
        glm::vec3 transverseArchMedial{0.0f};
        glm::vec3 transverseArchLateral{0.0f};
        float footLength = 0.24f;
        float footWidth = 0.095f;

        // ── Muscle attachment landmarks ───────────────────────────────
        glm::vec3 gluteusMaximusOrigin{0.0f};
        glm::vec3 gluteusMaximusInsertion{0.0f};
        glm::vec3 gluteusMediusOrigin{0.0f};
        glm::vec3 gluteusMediusInsertion{0.0f};
        glm::vec3 gluteusMinimusOrigin{0.0f};
        glm::vec3 gluteusMinimusInsertion{0.0f};
        glm::vec3 tensorFasciaeLataeOrigin{0.0f};
        glm::vec3 tensorFasciaeLataeInsertion{0.0f};
        glm::vec3 iliopsoasOrigin{0.0f};
        glm::vec3 iliopsoasInsertion{0.0f};
        glm::vec3 piriformisOrigin{0.0f};
        glm::vec3 piriformisInsertion{0.0f};
        glm::vec3 obturatorInternusOrigin{0.0f};
        glm::vec3 obturatorInternusInsertion{0.0f};
        glm::vec3 obturatorExternusOrigin{0.0f};
        glm::vec3 obturatorExternusInsertion{0.0f};
        glm::vec3 superiorGemellusOrigin{0.0f};
        glm::vec3 superiorGemellusInsertion{0.0f};
        glm::vec3 inferiorGemellusOrigin{0.0f};
        glm::vec3 inferiorGemellusInsertion{0.0f};
        glm::vec3 quadratusFemorisOrigin{0.0f};
        glm::vec3 quadratusFemorisInsertion{0.0f};
        glm::vec3 rectusFemorisOrigin{0.0f};
        glm::vec3 rectusFemorisInsertion{0.0f};
        glm::vec3 vastusLateralisOrigin{0.0f};
        glm::vec3 vastusLateralisInsertion{0.0f};
        glm::vec3 vastusMedialisOrigin{0.0f};
        glm::vec3 vastusMedialisInsertion{0.0f};
        glm::vec3 vastusIntermediusOrigin{0.0f};
        glm::vec3 vastusIntermediusInsertion{0.0f};
        glm::vec3 sartoriusOrigin{0.0f};
        glm::vec3 sartoriusInsertion{0.0f};
        glm::vec3 gracilisOrigin{0.0f};
        glm::vec3 gracilisInsertion{0.0f};
        glm::vec3 pectineusOrigin{0.0f};
        glm::vec3 pectineusInsertion{0.0f};
        glm::vec3 adductorLongusOrigin{0.0f};
        glm::vec3 adductorLongusInsertion{0.0f};
        glm::vec3 adductorBrevisOrigin{0.0f};
        glm::vec3 adductorBrevisInsertion{0.0f};
        glm::vec3 adductorMagnusOrigin{0.0f};
        glm::vec3 adductorMagnusInsertion{0.0f};
        glm::vec3 bicepsFemorisLongOrigin{0.0f};
        glm::vec3 bicepsFemorisLongInsertion{0.0f};
        glm::vec3 bicepsFemorisShortOrigin{0.0f};
        glm::vec3 bicepsFemorisShortInsertion{0.0f};
        glm::vec3 semitendinosusOrigin{0.0f};
        glm::vec3 semitendinosusInsertion{0.0f};
        glm::vec3 semimembranosusOrigin{0.0f};
        glm::vec3 semimembranosusInsertion{0.0f};
        glm::vec3 popliteusOrigin{0.0f};
        glm::vec3 popliteusInsertion{0.0f};
        glm::vec3 tibialisAnteriorOrigin{0.0f};
        glm::vec3 tibialisAnteriorInsertion{0.0f};
        glm::vec3 extensorHallucisLongusOrigin{0.0f};
        glm::vec3 extensorHallucisLongusInsertion{0.0f};
        glm::vec3 extensorDigitorumLongusOrigin{0.0f};
        glm::vec3 extensorDigitorumLongusInsertion{0.0f};
        glm::vec3 fibularisLongusOrigin{0.0f};
        glm::vec3 fibularisLongusInsertion{0.0f};
        glm::vec3 fibularisBrevisOrigin{0.0f};
        glm::vec3 fibularisBrevisInsertion{0.0f};
        glm::vec3 gastrocnemiusMedialisOrigin{0.0f};
        glm::vec3 gastrocnemiusMedialisInsertion{0.0f};
        glm::vec3 gastrocnemiusLateralisOrigin{0.0f};
        glm::vec3 gastrocnemiusLateralisInsertion{0.0f};
        glm::vec3 soleusOrigin{0.0f};
        glm::vec3 soleusInsertion{0.0f};
        glm::vec3 plantarisOrigin{0.0f};
        glm::vec3 plantarisInsertion{0.0f};
        glm::vec3 tibialisPosteriorOrigin{0.0f};
        glm::vec3 tibialisPosteriorInsertion{0.0f};
        glm::vec3 flexorHallucisLongusOrigin{0.0f};
        glm::vec3 flexorHallucisLongusInsertion{0.0f};
        glm::vec3 flexorDigitorumLongusOrigin{0.0f};
        glm::vec3 flexorDigitorumLongusInsertion{0.0f};
        glm::vec3 extensorDigitorumBrevisOrigin{0.0f};
        glm::vec3 extensorDigitorumBrevisInsertion{0.0f};
        glm::vec3 extensorHallucisBrevisOrigin{0.0f};
        glm::vec3 extensorHallucisBrevisInsertion{0.0f};
        glm::vec3 abductorHallucisOrigin{0.0f};
        glm::vec3 abductorHallucisInsertion{0.0f};
        glm::vec3 flexorDigitorumBrevisOrigin{0.0f};
        glm::vec3 flexorDigitorumBrevisInsertion{0.0f};
        glm::vec3 abductorDigitiMinimiOrigin{0.0f};
        glm::vec3 abductorDigitiMinimiInsertion{0.0f};
        glm::vec3 quadratusPlantaeOrigin{0.0f};
        glm::vec3 quadratusPlantaeInsertion{0.0f};
        glm::vec3 lumbricalsOrigin{0.0f};
        glm::vec3 lumbricalsInsertion{0.0f};
        glm::vec3 plantarInterosseiOrigin{0.0f};
        glm::vec3 plantarInterosseiInsertion{0.0f};
        glm::vec3 dorsalInterosseiOrigin{0.0f};
        glm::vec3 dorsalInterosseiInsertion{0.0f};
        glm::vec3 flexorHallucisBrevisOrigin{0.0f};
        glm::vec3 flexorHallucisBrevisInsertion{0.0f};
        glm::vec3 adductorHallucisOrigin{0.0f};
        glm::vec3 adductorHallucisInsertion{0.0f};
        glm::vec3 flexorDigitiMinimiBrevisOrigin{0.0f};
        glm::vec3 flexorDigitiMinimiBrevisInsertion{0.0f};

        // ── Ligament / retinaculum attachment landmarks ───────────────
        glm::vec3 iliofemoralOrigin{0.0f};
        glm::vec3 iliofemoralInsertion{0.0f};
        glm::vec3 pubofemoralOrigin{0.0f};
        glm::vec3 pubofemoralInsertion{0.0f};
        glm::vec3 ischiofemoralOrigin{0.0f};
        glm::vec3 ischiofemoralInsertion{0.0f};
        glm::vec3 ligamentumTeresOrigin{0.0f};
        glm::vec3 ligamentumTeresInsertion{0.0f};
        glm::vec3 deltoidOrigin{0.0f};
        glm::vec3 deltoidNavicularInsertion{0.0f};
        glm::vec3 deltoidCalcanealInsertion{0.0f};
        glm::vec3 atflOrigin{0.0f};
        glm::vec3 atflInsertion{0.0f};
        glm::vec3 ptflOrigin{0.0f};
        glm::vec3 ptflInsertion{0.0f};
        glm::vec3 cflOrigin{0.0f};
        glm::vec3 cflInsertion{0.0f};
        glm::vec3 syndesmosisAnteriorOrigin{0.0f};
        glm::vec3 syndesmosisAnteriorInsertion{0.0f};
        glm::vec3 syndesmosisPosteriorOrigin{0.0f};
        glm::vec3 syndesmosisPosteriorInsertion{0.0f};
        glm::vec3 springOrigin{0.0f};
        glm::vec3 springInsertion{0.0f};
        glm::vec3 longPlantarOrigin{0.0f};
        glm::vec3 longPlantarInsertion{0.0f};
        glm::vec3 shortPlantarOrigin{0.0f};
        glm::vec3 shortPlantarInsertion{0.0f};
        glm::vec3 plantarAponeurosisOrigin{0.0f};
        glm::vec3 plantarAponeurosisInsertion{0.0f};
        glm::vec3 intertarsalLigamentPoint{0.0f};
        glm::vec3 mtpLigamentPoint{0.0f};
        glm::vec3 ipLigamentPoint{0.0f};
    };

    struct Layout {
        float stature = 1.75f;
        float base = 1.0f;
        float robust = 1.0f;
        float scale = 1.0f;
        std::array<Side, 2> sides{};
    };

    static Layout build(const CharacterSkeleton& skeleton,
                        const CharacterAnatomyProfile& profile);
    static bool landmarkPoint(const Layout& layout, const char* key,
                              glm::vec3& out);
    static std::vector<std::string> landmarkKeys();
};
