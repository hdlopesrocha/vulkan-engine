#include "src/core/character/CardiopulmonaryCatalogue.hpp"

#include <set>

namespace {

struct Builder {
    std::vector<CardiopulmonaryStructure> out;

    CardiopulmonaryStructure& add(
        const char* id, const char* display, CardiopulmonaryStructureKind kind,
        AnatomicalLayer layer, CharacterRegion region, CharacterBoneId bone,
        uint32_t side, bool deep, const char* parent, const char* inlet,
        const char* outlet, float wallMm, const char* description) {
        CardiopulmonaryStructure s;
        s.id = id;
        s.displayName = display;
        s.description = description;
        s.kind = kind;
        s.layer = layer;
        s.region = region;
        s.bone = bone;
        s.side = side;
        s.deep = deep;
        s.parentId = parent ? parent : "";
        s.inletId = inlet ? inlet : "";
        s.outletId = outlet ? outlet : "";
        s.wallThicknessMm = wallMm;
        out.push_back(std::move(s));
        return out.back();
    }
};

CharacterRegion sideRegion(uint32_t side, CharacterRegion left,
                           CharacterRegion right) {
    return side == 1u ? left : (side == 2u ? right : left);
}

CharacterBoneId sideBone(uint32_t side, CharacterBoneId left,
                         CharacterBoneId right) {
    return side == 1u ? left : (side == 2u ? right : left);
}

}  // namespace

std::vector<CardiopulmonaryStructure>
CardiopulmonaryCatalogue::createDefaultHuman() {
    Builder b;
    using K = CardiopulmonaryStructureKind;
    using L = AnatomicalLayer;
    using R = CharacterRegion;
    using B = CharacterBoneId;
    constexpr uint32_t Mid = 0u, Left = 1u, Right = 2u;

    // ── Heart chambers, walls, valves, support and conduction ─────────
    b.add("heart.chamber.ra", "Right Atrium", K::HeartChamber,
          L::HeartEndocardium, R::Thorax, B::Chest, Right, false,
          "heart.wall.endocardium", "vena.cava.superior", "valve.tricuspid",
          2.0f, "right atrium receiving SVC/IVC/coronary sinus blood");
    b.add("heart.chamber.rv", "Right Ventricle", K::HeartChamber,
          L::HeartEndocardium, R::Thorax, B::Chest, Right, false,
          "heart.wall.endocardium", "valve.tricuspid", "valve.pulmonary",
          4.5f, "crescentic thin-walled right ventricle with outflow tract");
    b.add("heart.chamber.la", "Left Atrium", K::HeartChamber,
          L::HeartEndocardium, R::Thorax, B::Chest, Left, false,
          "heart.wall.endocardium", "pulmonary.vein.left_superior",
          "valve.mitral", 3.0f,
          "posterior left atrium receiving four pulmonary veins");
    b.add("heart.chamber.lv", "Left Ventricle", K::HeartChamber,
          L::HeartEndocardium, R::Thorax, B::Chest, Left, false,
          "heart.wall.endocardium", "valve.mitral", "valve.aortic",
          11.0f, "thick-walled systemic left ventricle tapering to apex");
    b.add("heart.auricle.right", "Right Auricle", K::HeartChamber,
          L::HeartEndocardium, R::Thorax, B::Chest, Right, false,
          "heart.chamber.ra", "", "", 1.5f, "pectinate right atrial appendage");
    b.add("heart.auricle.left", "Left Auricle", K::HeartChamber,
          L::HeartEndocardium, R::Thorax, B::Chest, Left, false,
          "heart.chamber.la", "", "", 1.5f, "left atrial appendage over outflow");
    b.add("heart.septum.interventricular", "Interventricular Septum",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Mid, false,
          "heart.wall.myocardium", "", "", 9.0f,
          "muscular and membranous ventricular septum");
    b.add("heart.septum.interatrial", "Interatrial Septum",
          K::HeartSupport, L::HeartEndocardium, R::Thorax, B::Chest, Mid, false,
          "heart.wall.endocardium", "", "", 2.0f,
          "interatrial septum containing fossa ovalis");
    b.add("heart.moderator_band", "Moderator Band",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Right, false,
          "heart.chamber.rv", "", "", 2.5f,
          "septomarginal trabecula carrying right bundle branch");
    b.add("heart.trabeculae.rv", "Right Ventricular Trabeculae Carneae",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Right, false,
          "heart.chamber.rv", "", "", 1.2f, "coarse apical trabeculations");
    b.add("heart.trabeculae.lv", "Left Ventricular Trabeculae Carneae",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Left, false,
          "heart.chamber.lv", "", "", 1.0f, "fine apical trabeculations");
    b.add("heart.pectinate.ra", "Right Atrial Pectinate Muscles",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Right, false,
          "heart.auricle.right", "", "", 0.8f, "parallel pectinate ridges");
    b.add("heart.pectinate.la", "Left Atrial Pectinate Muscles",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Left, false,
          "heart.auricle.left", "", "", 0.8f, "left auricular pectinate ridges");
    b.add("heart.papillary.rv", "Right Ventricular Papillary Muscles",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Right, false,
          "heart.chamber.rv", "", "", 2.0f,
          "anterior/posterior/septal papillary attachments");
    b.add("heart.papillary.lv", "Left Ventricular Papillary Muscles",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Left, false,
          "heart.chamber.lv", "", "", 2.4f,
          "anterolateral and posteromedial papillary muscles");
    b.add("heart.chordae.rv", "Tricuspid Chordae Tendineae",
          K::HeartValve, L::HeartValve, R::Thorax, B::Chest, Right, false,
          "valve.tricuspid", "", "", 0.5f, "right atrioventricular chordae");
    b.add("heart.chordae.lv", "Mitral Chordae Tendineae",
          K::HeartValve, L::HeartValve, R::Thorax, B::Chest, Left, false,
          "valve.mitral", "", "", 0.5f, "left atrioventricular chordae");
    b.add("heart.fossa_ovalis", "Fossa Ovalis",
          K::HeartSupport, L::HeartEndocardium, R::Thorax, B::Chest, Mid, false,
          "heart.septum.interatrial", "", "", 0.8f,
          "oval fossa on right atrial side of interatrial septum");
    b.add("heart.crista_terminalis", "Crista Terminalis",
          K::HeartSupport, L::HeartMyocardium, R::Thorax, B::Chest, Right, false,
          "heart.chamber.ra", "", "", 1.4f,
          "smooth/pectinate junction ridge of right atrium");
    b.add("heart.wall.endocardium", "Endocardium", K::HeartWallLayer,
          L::HeartEndocardium, R::Thorax, B::Chest, Mid, false, "", "", "",
          0.6f, "inner endocardial lining of all four chambers and valves");
    b.add("heart.wall.myocardium", "Myocardium", K::HeartWallLayer,
          L::HeartMyocardium, R::Thorax, B::Chest, Mid, false, "", "", "",
          10.0f, "atrial/ventricular/septal myocardial wall");
    b.add("heart.wall.epicardium", "Epicardium", K::HeartWallLayer,
          L::HeartEpicardium, R::Thorax, B::Chest, Mid, false, "", "", "",
          0.7f, "visceral serous pericardium/epicardial surface");
    b.add("pericardium.fibrous", "Fibrous Pericardium", K::PleuraPericardium,
          L::Pericardium, R::Thorax, B::Chest, Mid, false, "", "", "",
          1.2f, "outer inelastic fibrous pericardial sac");
    b.add("pericardium.serous_parietal", "Parietal Serous Pericardium",
          K::PleuraPericardium, L::Pericardium, R::Thorax, B::Chest, Mid, false,
          "pericardium.fibrous", "", "", 0.3f, "parietal layer lining fibrous sac");
    b.add("pericardium.cavity", "Pericardial Cavity", K::PleuraPericardium,
          L::Pericardium, R::Thorax, B::Chest, Mid, false,
          "pericardium.fibrous", "", "", 0.0f, "potential serous cavity around heart");
    b.add("pericardium.serous_visceral", "Visceral Serous Pericardium",
          K::PleuraPericardium, L::HeartEpicardium, R::Thorax, B::Chest, Mid,
          false, "pericardium.fibrous", "", "", 0.3f,
          "epicardial visceral layer covering myocardium and coronaries");
    b.add("valve.tricuspid", "Tricuspid Valve", K::HeartValve,
          L::HeartValve, R::Thorax, B::Chest, Right, false,
          "valve.fibrous_skeleton", "heart.chamber.ra", "heart.chamber.rv",
          1.2f, "three-leaflet right atrioventricular valve with chordae");
    b.add("valve.pulmonary", "Pulmonary Valve", K::HeartValve,
          L::HeartValve, R::Thorax, B::Chest, Right, false,
          "valve.fibrous_skeleton", "heart.chamber.rv", "pulmonary.trunk",
          1.0f, "three semilunar cusps at right ventricular outflow");
    b.add("valve.mitral", "Mitral Valve", K::HeartValve,
          L::HeartValve, R::Thorax, B::Chest, Left, false,
          "valve.fibrous_skeleton", "heart.chamber.la", "heart.chamber.lv",
          1.4f, "bicuspid left atrioventricular valve with chordae");
    b.add("valve.aortic", "Aortic Valve", K::HeartValve,
          L::HeartValve, R::Thorax, B::Chest, Left, false,
          "valve.fibrous_skeleton", "heart.chamber.lv", "aorta.root",
          1.5f, "three semilunar aortic cusps in fibrous root");
    b.add("valve.fibrous_skeleton", "Fibrous Cardiac Skeleton",
          K::HeartSupport, L::HeartValve, R::Thorax, B::Chest, Mid, false,
          "heart.wall.myocardium", "", "", 2.5f,
          "interconnected fibrous annuli and central fibrous body");
    b.add("valve.tricuspid.annulus", "Tricuspid Annulus", K::HeartSupport,
          L::HeartValve, R::Thorax, B::Chest, Right, false,
          "valve.fibrous_skeleton", "", "", 1.5f, "right AV fibrous annulus");
    b.add("valve.mitral.annulus", "Mitral Annulus", K::HeartSupport,
          L::HeartValve, R::Thorax, B::Chest, Left, false,
          "valve.fibrous_skeleton", "", "", 1.5f, "left AV fibrous annulus");
    b.add("valve.aortic.annulus", "Aortic Annulus", K::HeartSupport,
          L::HeartValve, R::Thorax, B::Chest, Left, false,
          "valve.fibrous_skeleton", "", "", 1.5f, "aortic root fibrous ring");
    b.add("valve.pulmonary.annulus", "Pulmonary Annulus", K::HeartSupport,
          L::HeartValve, R::Thorax, B::Chest, Right, false,
          "valve.fibrous_skeleton", "", "", 1.2f, "pulmonary root fibrous ring");

    b.add("conduction.sa_node", "Sinoatrial Node", K::HeartConduction,
          L::HeartConduction, R::Thorax, B::Chest, Right, false,
          "heart.chamber.ra", "", "conduction.av_node", 3.0f,
          "subepicardial SA pacemaker near SVC/right atrial junction");
    b.add("conduction.av_node", "Atrioventricular Node", K::HeartConduction,
          L::HeartConduction, R::Thorax, B::Chest, Mid, false,
          "heart.septum.interatrial", "conduction.sa_node",
          "conduction.av_bundle", 2.5f,
          "AV nodal delay at triangle of Koch");
    b.add("conduction.av_bundle", "Atrioventricular Bundle of His",
          K::HeartConduction, L::HeartConduction, R::Thorax, B::Chest, Mid,
          false, "heart.septum.interventricular", "conduction.av_node", "", 1.4f,
          "penetrating His bundle through fibrous skeleton");
    b.add("conduction.right_bundle", "Right Bundle Branch", K::HeartConduction,
          L::HeartConduction, R::Thorax, B::Chest, Right, false,
          "conduction.av_bundle", "", "conduction.purkinje", 0.9f,
          "right subendocardial bundle branch travelling on moderator band");
    b.add("conduction.left_bundle", "Left Bundle Branch", K::HeartConduction,
          L::HeartConduction, R::Thorax, B::Chest, Left, false,
          "conduction.av_bundle", "", "conduction.purkinje", 0.9f,
          "broad left bundle fanning down interventricular septum");
    b.add("conduction.purkinje", "Purkinje Fibre Network", K::HeartConduction,
          L::HeartConduction, R::Thorax, B::Chest, Mid, false,
          "conduction.left_bundle", "conduction.right_bundle", "", 0.4f,
          "subendocardial ventricular Purkinje arborization");

    // ── Coronary circulation ───────────────────────────────────────────
    b.add("coronary.lca", "Left Coronary Artery", K::CoronaryArtery,
          L::CoronaryArtery, R::Thorax, B::Chest, Left, false,
          "aorta.root", "", "coronary.lad", 3.0f,
          "left main coronary artery from left aortic sinus");
    b.add("coronary.lad", "Left Anterior Descending Artery", K::CoronaryArtery,
          L::CoronaryArtery, R::Thorax, B::Chest, Left, false,
          "coronary.lca", "", "coronary.diagonal", 2.5f,
          "anterior interventricular groove branch to apex");
    b.add("coronary.circumflex", "Left Circumflex Artery", K::CoronaryArtery,
          L::CoronaryArtery, R::Thorax, B::Chest, Left, false,
          "coronary.lca", "", "coronary.marginal", 2.3f,
          "left atrioventricular groove branch");
    b.add("coronary.diagonal", "Diagonal Coronary Branch", K::CoronaryArtery,
          L::CoronaryArtery, R::Thorax, B::Chest, Left, false,
          "coronary.lad", "", "", 1.4f, "diagonal branch over left ventricular free wall");
    b.add("coronary.marginal", "Obtuse Marginal Artery", K::CoronaryArtery,
          L::CoronaryArtery, R::Thorax, B::Chest, Left, false,
          "coronary.circumflex", "", "", 1.4f, "obtuse marginal branch of circumflex");
    b.add("coronary.septal", "Septal Perforator Branch", K::CoronaryArtery,
          L::CoronaryArtery, R::Thorax, B::Chest, Mid, false,
          "coronary.lad", "", "", 0.8f, "septal perforating branch into septum");
    b.add("coronary.rca", "Right Coronary Artery", K::CoronaryArtery,
          L::CoronaryArtery, R::Thorax, B::Chest, Right, false,
          "aorta.root", "", "coronary.pda", 3.0f,
          "right coronary artery in right atrioventricular groove");
    b.add("coronary.pda", "Posterior Descending Artery", K::CoronaryArtery,
          L::CoronaryArtery, R::Thorax, B::Chest, Right, false,
          "coronary.rca", "", "coronary.plv", 2.0f,
          "posterior interventricular branch (right-dominant circulation)");
    b.add("coronary.plv", "Posterior Left Ventricular Branch",
          K::CoronaryArtery, L::CoronaryArtery, R::Thorax, B::Chest, Right,
          false, "coronary.pda", "", "", 1.4f,
          "posterolateral branch supplying inferior left ventricle");
    b.add("coronary.vein.great", "Great Cardiac Vein", K::CoronaryVein,
          L::CoronaryVein, R::Thorax, B::Chest, Left, false,
          "coronary.sinus", "", "coronary.sinus", 1.6f,
          "anterior interventricular vein draining to coronary sinus");
    b.add("coronary.vein.middle", "Middle Cardiac Vein", K::CoronaryVein,
          L::CoronaryVein, R::Thorax, B::Chest, Mid, false,
          "coronary.sinus", "", "coronary.sinus", 1.5f,
          "posterior interventricular vein draining to coronary sinus");
    b.add("coronary.vein.small", "Small Cardiac Vein", K::CoronaryVein,
          L::CoronaryVein, R::Thorax, B::Chest, Right, false,
          "coronary.sinus", "", "coronary.sinus", 1.2f,
          "right AV groove vein draining to coronary sinus");
    b.add("coronary.sinus", "Coronary Sinus", K::CoronaryVein,
          L::CoronaryVein, R::Thorax, B::Chest, Right, false,
          "heart.chamber.ra", "coronary.vein.great", "heart.chamber.ra",
          3.0f, "coronary venous sinus opening into right atrium");

    // ── Lungs and fissures ─────────────────────────────────────────────
    b.add("lung.right.upper", "Right Upper Lobe", K::LungLobe,
          L::LungParenchyma, R::Thorax, B::Chest, Right, false,
          "airway.main.right", "", "", 0.0f,
          "superior right lobe above horizontal fissure");
    b.add("lung.right.middle", "Right Middle Lobe", K::LungLobe,
          L::LungParenchyma, R::Thorax, B::Chest, Right, false,
          "airway.main.right", "", "", 0.0f,
          "wedge-shaped right middle lobe between horizontal/oblique fissures");
    b.add("lung.right.lower", "Right Lower Lobe", K::LungLobe,
          L::LungParenchyma, R::Thorax, B::Chest, Right, false,
          "airway.main.right", "", "", 0.0f,
          "posteroinferior right lower lobe with diaphragmatic base");
    b.add("lung.left.upper", "Left Upper Lobe", K::LungLobe,
          L::LungParenchyma, R::Thorax, B::Chest, Left, false,
          "airway.main.left", "", "", 0.0f,
          "left upper lobe with cardiac notch and lingula");
    b.add("lung.left.lower", "Left Lower Lobe", K::LungLobe,
          L::LungParenchyma, R::Thorax, B::Chest, Left, false,
          "airway.main.left", "", "", 0.0f,
          "left lower lobe below oblique fissure");
    b.add("lung.left.lingula", "Lingula", K::LungLobe, L::LungParenchyma,
          R::Thorax, B::Chest, Left, false, "lung.left.upper", "", "", 0.0f,
          "tongue-like anterior lingular projection of left upper lobe");
    b.add("fissure.right.horizontal", "Right Horizontal Fissure",
          K::LungFissure, L::LungParenchyma, R::Thorax, B::Chest, Right, false,
          "lung.right.middle", "", "", 1.0f, "horizontal fissure between RUL/RML");
    b.add("fissure.right.oblique", "Right Oblique Fissure",
          K::LungFissure, L::LungParenchyma, R::Thorax, B::Chest, Right, false,
          "lung.right.lower", "", "", 1.0f, "oblique fissure between upper/middle and lower lobes");
    b.add("fissure.left.oblique", "Left Oblique Fissure",
          K::LungFissure, L::LungParenchyma, R::Thorax, B::Chest, Left, false,
          "lung.left.lower", "", "", 1.0f, "left oblique fissure separating upper/lower lobes");

    // ── Tracheobronchial tree and alveoli ─────────────────────────────
    b.add("airway.trachea", "Trachea", K::AirwayTrachea,
          L::TracheaBronchi, R::Neck, B::Neck, Mid, false, "", "",
          "airway.carina", 8.0f, "cartilaginous trachea descending to carina");
    b.add("airway.carina", "Carina", K::AirwayTrachea,
          L::TracheaBronchi, R::Thorax, B::Chest, Mid, false,
          "airway.trachea", "airway.trachea", "", 7.0f,
          "tracheal bifurcation ridge");
    b.add("airway.main.right", "Right Main Bronchus", K::AirwayBronchus,
          L::TracheaBronchi, R::Thorax, B::Chest, Right, false,
          "airway.carina", "airway.trachea", "airway.lobar.right_upper",
          6.5f, "shorter wider right main bronchus");
    b.add("airway.main.left", "Left Main Bronchus", K::AirwayBronchus,
          L::TracheaBronchi, R::Thorax, B::Chest, Left, false,
          "airway.carina", "airway.trachea", "airway.lobar.left_upper",
          6.0f, "longer more horizontal left main bronchus");
    b.add("airway.lobar.right_upper", "Right Upper Lobar Bronchus",
          K::AirwayBronchus, L::TracheaBronchi, R::Thorax, B::Chest, Right,
          false, "airway.main.right", "airway.main.right",
          "airway.seg.right_upper_apical", 5.0f, "right upper lobe bronchus");
    b.add("airway.lobar.right_middle", "Right Middle Lobar Bronchus",
          K::AirwayBronchus, L::TracheaBronchi, R::Thorax, B::Chest, Right,
          false, "airway.main.right", "airway.main.right",
          "airway.seg.right_middle_lateral", 4.5f, "right middle lobe bronchus");
    b.add("airway.lobar.right_lower", "Right Lower Lobar Bronchus",
          K::AirwayBronchus, L::TracheaBronchi, R::Thorax, B::Chest, Right,
          false, "airway.main.right", "airway.main.right",
          "airway.seg.right_lower_superior", 5.0f, "right lower lobe bronchus");
    b.add("airway.lobar.left_upper", "Left Upper Lobar Bronchus",
          K::AirwayBronchus, L::TracheaBronchi, R::Thorax, B::Chest, Left,
          false, "airway.main.left", "airway.main.left",
          "airway.seg.left_upper_apicoposterior", 4.8f, "left upper lobe bronchus");
    b.add("airway.lobar.left_lower", "Left Lower Lobar Bronchus",
          K::AirwayBronchus, L::TracheaBronchi, R::Thorax, B::Chest, Left,
          false, "airway.main.left", "airway.main.left",
          "airway.seg.left_lower_superior", 4.8f, "left lower lobe bronchus");

    const struct SegmentSpec {
        const char* key; const char* display; uint32_t side;
        CharacterRegion region; CharacterBoneId bone;
        const char* parent; const char* lobe; CharacterBoneId lobeBone;
    } segments[] = {
        {"right_upper_apical", "Right Upper Apical Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_upper", "lung.right.upper", B::Chest},
        {"right_upper_posterior", "Right Upper Posterior Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_upper", "lung.right.upper", B::Chest},
        {"right_upper_anterior", "Right Upper Anterior Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_upper", "lung.right.upper", B::Chest},
        {"right_middle_lateral", "Right Middle Lateral Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_middle", "lung.right.middle", B::Chest},
        {"right_middle_medial", "Right Middle Medial Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_middle", "lung.right.middle", B::Chest},
        {"right_lower_superior", "Right Lower Superior Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_lower", "lung.right.lower", B::Chest},
        {"right_lower_medial_basal", "Right Lower Medial Basal Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_lower", "lung.right.lower", B::Chest},
        {"right_lower_anterior_basal", "Right Lower Anterior Basal Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_lower", "lung.right.lower", B::Chest},
        {"right_lower_lateral_basal", "Right Lower Lateral Basal Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_lower", "lung.right.lower", B::Chest},
        {"right_lower_posterior_basal", "Right Lower Posterior Basal Segmental Bronchus", Right, R::Thorax, B::Chest, "airway.lobar.right_lower", "lung.right.lower", B::Chest},
        {"left_upper_apicoposterior", "Left Upper Apicoposterior Segmental Bronchus", Left, R::Thorax, B::Chest, "airway.lobar.left_upper", "lung.left.upper", B::Chest},
        {"left_upper_anterior", "Left Upper Anterior Segmental Bronchus", Left, R::Thorax, B::Chest, "airway.lobar.left_upper", "lung.left.upper", B::Chest},
        {"left_upper_superior_lingular", "Left Upper Superior Lingular Segmental Bronchus", Left, R::Thorax, B::Chest, "airway.lobar.left_upper", "lung.left.upper", B::Chest},
        {"left_upper_inferior_lingular", "Left Upper Inferior Lingular Segmental Bronchus", Left, R::Thorax, B::Chest, "airway.lobar.left_upper", "lung.left.lingula", B::Chest},
        {"left_lower_superior", "Left Lower Superior Segmental Bronchus", Left, R::Thorax, B::Chest, "airway.lobar.left_lower", "lung.left.lower", B::Chest},
        {"left_lower_anteromedial_basal", "Left Lower Anteromedial Basal Segmental Bronchus", Left, R::Thorax, B::Chest, "airway.lobar.left_lower", "lung.left.lower", B::Chest},
        {"left_lower_lateral_basal", "Left Lower Lateral Basal Segmental Bronchus", Left, R::Thorax, B::Chest, "airway.lobar.left_lower", "lung.left.lower", B::Chest},
        {"left_lower_posterior_basal", "Left Lower Posterior Basal Segmental Bronchus", Left, R::Thorax, B::Chest, "airway.lobar.left_lower", "lung.left.lower", B::Chest},
    };
    for (const auto& seg : segments) {
        const std::string id = std::string("airway.seg.") + seg.key;
        b.add(id.c_str(), seg.display, K::AirwayBronchus, L::TracheaBronchi,
              seg.region, seg.bone, seg.side, false, seg.parent, seg.parent,
              "", 3.8f,
              "bronchopulmonary segmental bronchus with cartilage support");
        (void)seg.lobe;
        (void)seg.lobeBone;
    }
    const struct LobeAirway {
        const char* key; const char* lobe; uint32_t side;
    } lobeAirways[] = {
        {"right_upper", "airway.lobar.right_upper", Right},
        {"right_middle", "airway.lobar.right_middle", Right},
        {"right_lower", "airway.lobar.right_lower", Right},
        {"left_upper", "airway.lobar.left_upper", Left},
        {"left_lower", "airway.lobar.left_lower", Left},
    };
    for (const auto& la : lobeAirways) {
        std::string subId = std::string("airway.subseg.") + la.key;
        std::string subDisp = std::string("Subsegmental Bronchus ") + la.key;
        std::string termId = std::string("airway.bronchiole.terminal.") + la.key;
        std::string respId = std::string("airway.bronchiole.respiratory.") + la.key;
        b.add(subId.c_str(), subDisp.c_str(), K::AirwayBronchus,
              L::TracheaBronchi, R::Thorax, B::Chest, la.side, false,
              la.lobe, la.lobe, termId.c_str(), 2.2f,
              "subsegmental conducting bronchus");
        b.add(termId.c_str(), (std::string("Terminal Bronchiole ") + la.key).c_str(),
              K::AirwayBronchiole, L::Bronchioles, R::Thorax, B::Chest,
              la.side, false, subId.c_str(), subId.c_str(), respId.c_str(),
              1.0f, "terminal conducting bronchiole");
        b.add(respId.c_str(), (std::string("Respiratory Bronchiole ") + la.key).c_str(),
              K::AirwayBronchiole, L::Bronchioles, R::Thorax, B::Chest,
              la.side, false, termId.c_str(), termId.c_str(), "", 0.5f,
              "respiratory bronchiole with first alveolar outcroppings");
        std::string ductId = std::string("alveolar.duct.") + la.key;
        std::string sacId = std::string("alveolar.sac.") + la.key;
        std::string alvId = std::string("alveolar.alveoli.") + la.key;
        std::string capId = std::string("alveolar.capillary.") + la.key;
        b.add(ductId.c_str(), (std::string("Alveolar Duct ") + la.key).c_str(),
              K::AlveolarStructure, L::Alveoli, R::Thorax, B::Chest, la.side,
              false, respId.c_str(), respId.c_str(), sacId.c_str(), 0.2f,
              "alveolar duct leading to alveolar sac");
        b.add(sacId.c_str(), (std::string("Alveolar Sac ") + la.key).c_str(),
              K::AlveolarStructure, L::Alveoli, R::Thorax, B::Chest, la.side,
              false, ductId.c_str(), ductId.c_str(), alvId.c_str(), 0.1f,
              "cluster of representative alveoli");
        b.add(alvId.c_str(), (std::string("Representative Alveoli ") + la.key).c_str(),
              K::AlveolarStructure, L::Alveoli, R::Thorax, B::Chest, la.side,
              false, sacId.c_str(), sacId.c_str(), capId.c_str(), 0.05f,
              "thin-walled alveoli with septa");
        const std::string artSide = std::string("pulmonary.arteriole.") +
            (la.side == Left ? "left" : "right");
        const std::string venSide = std::string("pulmonary.venule.") +
            (la.side == Left ? "left" : "right");
        b.add(capId.c_str(), (std::string("Alveolar Capillary Bed ") + la.key).c_str(),
              K::AlveolarCapillary, L::Alveoli, R::Thorax, B::Chest, la.side,
              false, alvId.c_str(), artSide.c_str(), venSide.c_str(),
              0.02f, "alveolar-capillary interface for gas exchange");
    }

    // ── Pleura ─────────────────────────────────────────────────────────
    const struct PleuraSpec { const char* key; const char* disp; uint32_t side; } pleura[] = {
        {"right.upper", "Right Upper Visceral Pleura", Right},
        {"right.middle", "Right Middle Visceral Pleura", Right},
        {"right.lower", "Right Lower Visceral Pleura", Right},
        {"left.upper", "Left Upper Visceral Pleura", Left},
        {"left.lower", "Left Lower Visceral Pleura", Left},
    };
    for (const auto& p : pleura) {
        std::string id = std::string("pleura.") + p.key;
        b.add(id.c_str(), p.disp, K::PleuraPericardium, L::Pleura,
              R::Thorax, B::Chest, p.side, false, "", "", "", 1.0f,
              "visceral pleura continuous over lobe surfaces and fissures");
    }

    // ── Pulmonary circulation ─────────────────────────────────────────
    b.add("pulmonary.trunk", "Pulmonary Trunk", K::PulmonaryArtery,
          L::PulmonaryArtery, R::Thorax, B::Chest, Mid, false,
          "valve.pulmonary", "valve.pulmonary", "pulmonary.artery.right",
          12.0f, "pulmonary trunk from right ventricular outflow");
    b.add("pulmonary.artery.right", "Right Pulmonary Artery",
          K::PulmonaryArtery, L::PulmonaryArtery, R::Thorax, B::Chest, Right,
          false, "pulmonary.trunk", "pulmonary.trunk",
          "pulmonary.artery.lobar.right_upper", 9.0f,
          "right pulmonary artery passing to right hilum");
    b.add("pulmonary.artery.left", "Left Pulmonary Artery",
          K::PulmonaryArtery, L::PulmonaryArtery, R::Thorax, B::Chest, Left,
          false, "pulmonary.trunk", "pulmonary.trunk",
          "pulmonary.artery.lobar.left_upper", 9.0f,
          "left pulmonary artery arching to left hilum");
    const char* lobes[] = {"right_upper", "right_middle", "right_lower",
                           "left_upper", "left_lower"};
    for (int i = 0; i < 5; ++i) {
        const uint32_t side = i < 3 ? Right : Left;
        const char* parent = side == Right ? "pulmonary.artery.right"
                                           : "pulmonary.artery.left";
        std::string id = std::string("pulmonary.artery.lobar.") + lobes[i];
        std::string disp = std::string("Lobar Pulmonary Artery ") + lobes[i];
        b.add(id.c_str(), disp.c_str(), K::PulmonaryArtery, L::PulmonaryArtery,
              R::Thorax, B::Chest, side, false, parent, parent,
              "", 5.5f, "lobar pulmonary arterial branch accompanying bronchus");
    }
    for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
        const uint32_t side = sideIdx == 0 ? Right : Left;
        const char* sideKey = side == Right ? "right" : "left";
        const char* parent = side == Right ? "pulmonary.artery.right"
                                           : "pulmonary.artery.left";
        std::string artId = std::string("pulmonary.arteriole.") + sideKey;
        std::string capId = std::string("pulmonary.capillary.") + sideKey;
        std::string venId = std::string("pulmonary.venule.") + sideKey;
        b.add(artId.c_str(), (std::string("Pulmonary Arterioles ") + sideKey).c_str(),
              K::PulmonaryArtery, L::PulmonaryArtery, R::Thorax, B::Chest, side,
              true, parent, parent, capId.c_str(), 1.4f,
              "lobar/segmental pulmonary arteriolar tree");
        b.add(capId.c_str(), (std::string("Pulmonary Capillaries ") + sideKey).c_str(),
              K::AlveolarCapillary, L::Alveoli, R::Thorax, B::Chest, side, true,
              artId.c_str(), artId.c_str(), venId.c_str(), 0.05f,
              "alveolar capillary network");
        b.add(venId.c_str(), (std::string("Pulmonary Venules ") + sideKey).c_str(),
              K::PulmonaryVein, L::PulmonaryVein, R::Thorax, B::Chest, side, true,
              capId.c_str(), capId.c_str(), "", 1.4f,
              "pulmonary venules draining alveolar capillaries");
    }
    b.add("pulmonary.vein.right_superior", "Right Superior Pulmonary Vein",
          K::PulmonaryVein, L::PulmonaryVein, R::Thorax, B::Chest, Right, false,
          "pulmonary.venule.right", "pulmonary.venule.right",
          "heart.chamber.la", 7.0f, "right upper/middle lobe venous drainage");
    b.add("pulmonary.vein.right_inferior", "Right Inferior Pulmonary Vein",
          K::PulmonaryVein, L::PulmonaryVein, R::Thorax, B::Chest, Right, false,
          "pulmonary.venule.right", "pulmonary.venule.right",
          "heart.chamber.la", 7.0f, "right lower lobe venous drainage");
    b.add("pulmonary.vein.left_superior", "Left Superior Pulmonary Vein",
          K::PulmonaryVein, L::PulmonaryVein, R::Thorax, B::Chest, Left, false,
          "pulmonary.venule.left", "pulmonary.venule.left", "heart.chamber.la",
          7.0f, "left upper lobe/lingular venous drainage");
    b.add("pulmonary.vein.left_inferior", "Left Inferior Pulmonary Vein",
          K::PulmonaryVein, L::PulmonaryVein, R::Thorax, B::Chest, Left, false,
          "pulmonary.venule.left", "pulmonary.venule.left", "heart.chamber.la",
          7.0f, "left lower lobe venous drainage");

    // ── Systemic arteries ─────────────────────────────────────────────
    b.add("aorta.root", "Aortic Root", K::SystemicArtery,
          L::SystemicArtery, R::Thorax, B::Chest, Left, false,
          "valve.aortic", "valve.aortic", "aorta.ascending", 14.0f,
          "aortic root with sinuses of Valsalva");
    b.add("aorta.ascending", "Ascending Aorta", K::SystemicArtery,
          L::SystemicArtery, R::Thorax, B::Chest, Mid, false, "aorta.root",
          "aorta.root", "aorta.arch", 13.0f, "ascending thoracic aorta");
    b.add("aorta.arch", "Aortic Arch", K::SystemicArtery,
          L::SystemicArtery, R::Thorax, B::Chest, Mid, false, "aorta.ascending",
          "aorta.ascending", "aorta.descending_thoracic", 12.5f,
          "aortic arch giving brachiocephalic, left carotid, left subclavian");
    b.add("aorta.descending_thoracic", "Descending Thoracic Aorta",
          K::SystemicArtery, L::SystemicArtery, R::Thorax, B::Chest, Mid, false,
          "aorta.arch", "aorta.arch", "aorta.descending_abdominal", 11.5f,
          "posterior mediastinal descending aorta");
    b.add("aorta.descending_abdominal", "Descending Abdominal Aorta",
          K::SystemicArtery, L::SystemicArtery, R::Abdomen, B::Spine, Mid, false,
          "aorta.descending_thoracic", "aorta.descending_thoracic",
          "artery.common_iliac.left", 10.5f, "retroperitoneal abdominal aorta");
    b.add("aorta.brachiocephalic", "Brachiocephalic Trunk", K::SystemicArtery,
          L::SystemicArtery, R::Thorax, B::Chest, Right, false, "aorta.arch",
          "aorta.arch", "artery.right_common_carotid", 9.0f,
          "first arch branch to right carotid/subclavian");
    for (uint32_t side : {Left, Right}) {
        const char* key = side == Left ? "left" : "right";
        CharacterBoneId shoulderBone = sideBone(side, B::LeftShoulder, B::RightShoulder);
        CharacterBoneId elbowBone = sideBone(side, B::LeftElbow, B::RightElbow);
        CharacterBoneId wristBone = sideBone(side, B::LeftWrist, B::RightWrist);
        const char* parent = side == Right ? "aorta.brachiocephalic" : "aorta.arch";
        std::string ccId = std::string("artery.") + key + "_common_carotid";
        std::string subId = std::string("artery.") + key + "_subclavian";
        std::string axId = std::string("artery.") + key + "_axillary";
        std::string brId = std::string("artery.") + key + "_brachial";
        std::string raId = std::string("artery.") + key + "_radial";
        std::string ulId = std::string("artery.") + key + "_ulnar";
        b.add(ccId.c_str(), (std::string("Common Carotid Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery, R::Neck, B::Neck, side,
              false, parent, parent, "", 6.5f, "common carotid to carotid bifurcation");
        b.add(subId.c_str(), (std::string("Subclavian Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery, R::Thorax, shoulderBone,
              side, false, parent, parent, axId.c_str(), 6.5f,
              "subclavian artery to axillary continuation");
        b.add(axId.c_str(), (std::string("Axillary Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery,
              sideRegion(side, R::LeftUpperArm, R::RightUpperArm), shoulderBone,
              side, false, parent, subId.c_str(), brId.c_str(), 5.5f,
              "axillary artery in upper arm");
        b.add(brId.c_str(), (std::string("Brachial Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery,
              sideRegion(side, R::LeftUpperArm, R::RightUpperArm), elbowBone,
              side, false, axId.c_str(), axId.c_str(), raId.c_str(), 4.8f,
              "brachial artery to cubital bifurcation");
        b.add(raId.c_str(), (std::string("Radial Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery,
              sideRegion(side, R::LeftForearm, R::RightForearm), wristBone,
              side, false, brId.c_str(), brId.c_str(), "", 3.2f,
              "radial artery to wrist");
        b.add(ulId.c_str(), (std::string("Ulnar Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery,
              sideRegion(side, R::LeftForearm, R::RightForearm), wristBone,
              side, false, brId.c_str(), brId.c_str(), "", 3.2f,
              "ulnar artery to wrist");
    }
    b.add("artery.celiac", "Celiac Trunk", K::SystemicArtery,
          L::SystemicArtery, R::Abdomen, B::Spine, Mid, false,
          "aorta.descending_abdominal", "aorta.descending_abdominal", "",
          5.5f, "foregut visceral branch of abdominal aorta");
    b.add("artery.sma", "Superior Mesenteric Artery", K::SystemicArtery,
          L::SystemicArtery, R::Abdomen, B::Spine, Mid, false,
          "aorta.descending_abdominal", "aorta.descending_abdominal", "",
          5.8f, "midgut visceral branch of abdominal aorta");
    for (uint32_t side : {Left, Right}) {
        const char* key = side == Left ? "left" : "right";
        std::string renalId = std::string("artery.") + key + "_renal";
        b.add(renalId.c_str(), (std::string("Renal Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery, R::Abdomen, B::Spine,
              side, false, "aorta.descending_abdominal",
              "aorta.descending_abdominal", "", 4.5f,
              "paired renal artery to kidney hilum");
        CharacterBoneId hipBone = sideBone(side, B::LeftHip, B::RightHip);
        CharacterBoneId kneeBone = sideBone(side, B::LeftKnee, B::RightKnee);
        CharacterBoneId ankleBone = sideBone(side, B::LeftAnkle, B::RightAnkle);
        std::string commonId = std::string("artery.common_iliac.") + key;
        std::string intId = std::string("artery.internal_iliac.") + key;
        std::string extId = std::string("artery.external_iliac.") + key;
        std::string femId = std::string("artery.femoral.") + key;
        std::string popId = std::string("artery.popliteal.") + key;
        std::string tibId = std::string("artery.tibial.") + key;
        b.add(commonId.c_str(), (std::string("Common Iliac Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery, R::Pelvis, B::Pelvis, side,
              false, "aorta.descending_abdominal",
              "aorta.descending_abdominal", extId.c_str(), 7.5f,
              "common iliac artery");
        b.add(intId.c_str(), (std::string("Internal Iliac Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery, R::Pelvis, B::Pelvis, side,
              true, commonId.c_str(), commonId.c_str(), "", 5.0f,
              "pelvic visceral branch");
        b.add(extId.c_str(), (std::string("External Iliac Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery, R::Pelvis, B::Pelvis, side,
              false, commonId.c_str(), commonId.c_str(), femId.c_str(), 6.0f,
              "external iliac to inguinal ligament");
        b.add(femId.c_str(), (std::string("Femoral Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery,
              sideRegion(side, R::LeftThigh, R::RightThigh), hipBone, side, false,
              extId.c_str(), extId.c_str(), popId.c_str(), 5.5f,
              "femoral artery through thigh");
        b.add(popId.c_str(), (std::string("Popliteal Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery, R::Pelvis, kneeBone, side,
              false, femId.c_str(), femId.c_str(), tibId.c_str(), 4.5f,
              "popliteal artery behind knee");
        b.add(tibId.c_str(), (std::string("Tibial Artery ") + key).c_str(),
              K::SystemicArtery, L::SystemicArtery,
              sideRegion(side, R::LeftLowerLeg, R::RightLowerLeg), ankleBone,
              side, false, popId.c_str(), popId.c_str(), "", 3.8f,
              "anterior/posterior tibial runoff to ankle");
    }
    b.add("capillary.systemic.upper", "Systemic Upper-Body Capillaries",
          K::SystemicCapillary, L::SystemicVein, R::Thorax, B::Chest, Mid, true,
          "artery.right_brachial", "artery.right_brachial",
          "vena.brachial.right", 0.05f, "upper-body systemic capillary exchange bed");
    b.add("capillary.systemic.lower", "Systemic Lower-Body Capillaries",
          K::SystemicCapillary, L::SystemicVein, R::Pelvis, B::Pelvis, Mid, true,
          "artery.femoral.right", "artery.femoral.right",
          "vena.femoral.right", 0.05f, "lower-body systemic capillary exchange bed");

    // ── Systemic veins ────────────────────────────────────────────────
    b.add("vena.cava.superior", "Superior Vena Cava", K::SystemicVein,
          L::SystemicVein, R::Thorax, B::Chest, Right, false,
          "heart.chamber.ra", "vena.brachiocephalic.right", "heart.chamber.ra",
          12.0f, "SVC formed by brachiocephalic veins draining to RA");
    b.add("vena.cava.inferior", "Inferior Vena Cava", K::SystemicVein,
          L::SystemicVein, R::Abdomen, B::Spine, Right, false,
          "heart.chamber.ra", "vena.common_iliac.right", "heart.chamber.ra",
          14.0f, "IVC ascending retroperitoneally into RA");
    for (uint32_t side : {Left, Right}) {
        const char* key = side == Left ? "left" : "right";
        const char* sideParent = side == Right ? "vena.brachiocephalic.right"
                                               : "vena.brachiocephalic.left";
        std::string bcId = std::string("vena.brachiocephalic.") + key;
        std::string jugId = std::string("vena.jugular.internal.") + key;
        std::string ejId = std::string("vena.jugular.external.") + key;
        CharacterBoneId shoulderBone = sideBone(side, B::LeftShoulder, B::RightShoulder);
        std::string subId = std::string("vena.subclavian.") + key;
        std::string ceId = std::string("vena.cephalic.") + key;
        std::string baId = std::string("vena.basilic.") + key;
        std::string brId = std::string("vena.brachial.") + key;
        b.add(bcId.c_str(), (std::string("Brachiocephalic Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Thorax, B::Chest, side,
              false, "vena.cava.superior", "", "vena.cava.superior", 8.0f,
              "brachiocephalic vein to SVC confluence");
        b.add(jugId.c_str(), (std::string("Internal Jugular Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Neck, B::Neck, side, false,
              bcId.c_str(), "", bcId.c_str(), 6.0f, "deep internal jugular vein");
        b.add(ejId.c_str(), (std::string("External Jugular Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Neck, B::Neck, side, true,
              bcId.c_str(), "", bcId.c_str(), 3.5f, "superficial external jugular vein");
        b.add(subId.c_str(), (std::string("Subclavian Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Thorax, shoulderBone, side,
              false, bcId.c_str(), "", bcId.c_str(), 6.0f,
              "subclavian vein draining upper limb");
        b.add(ceId.c_str(), (std::string("Cephalic Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein,
              sideRegion(side, R::LeftForearm, R::RightForearm), shoulderBone,
              side, true, subId.c_str(), "", subId.c_str(), 2.5f,
              "superficial lateral upper-limb vein");
        b.add(baId.c_str(), (std::string("Basilic Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein,
              sideRegion(side, R::LeftForearm, R::RightForearm), shoulderBone,
              side, true, subId.c_str(), "", subId.c_str(), 2.5f,
              "superficial medial upper-limb vein");
        b.add(brId.c_str(), (std::string("Brachial Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein,
              sideRegion(side, R::LeftUpperArm, R::RightUpperArm), shoulderBone,
              side, false, subId.c_str(), "capillary.systemic.upper",
              subId.c_str(), 3.0f, "deep paired brachial vein");
        (void)sideParent;
    }
    b.add("vena.azygos", "Azygos Vein", K::SystemicVein, L::SystemicVein,
          R::Thorax, B::Chest, Right, true, "vena.cava.superior", "",
          "vena.cava.superior", 4.5f, "posterior thoracic azygos drainage to SVC");
    b.add("vena.hepatic", "Hepatic Vein", K::SystemicVein, L::SystemicVein,
          R::Abdomen, B::Spine, Mid, false, "vena.cava.inferior", "",
          "vena.cava.inferior", 7.0f, "hepatic venous drainage into IVC");
    for (uint32_t side : {Left, Right}) {
        const char* key = side == Left ? "left" : "right";
        std::string renId = std::string("vena.renal.") + key;
        b.add(renId.c_str(), (std::string("Renal Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Abdomen, B::Spine, side,
              false, "vena.cava.inferior", "", "vena.cava.inferior", 5.0f,
              "renal vein draining to IVC");
        CharacterBoneId hipBone = sideBone(side, B::LeftHip, B::RightHip);
        CharacterBoneId kneeBone = sideBone(side, B::LeftKnee, B::RightKnee);
        CharacterBoneId ankleBone = sideBone(side, B::LeftAnkle, B::RightAnkle);
        std::string commonId = std::string("vena.common_iliac.") + key;
        std::string intId = std::string("vena.internal_iliac.") + key;
        std::string extId = std::string("vena.external_iliac.") + key;
        std::string femId = std::string("vena.femoral.") + key;
        std::string popId = std::string("vena.popliteal.") + key;
        std::string sapId = std::string("vena.saphenous.great.") + key;
        b.add(commonId.c_str(), (std::string("Common Iliac Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Pelvis, B::Pelvis, side,
              false, "vena.cava.inferior", "", "vena.cava.inferior", 8.0f,
              "common iliac vein to IVC confluence");
        b.add(intId.c_str(), (std::string("Internal Iliac Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Pelvis, B::Pelvis, side,
              true, commonId.c_str(), "", commonId.c_str(), 5.0f,
              "pelvic visceral venous drainage");
        b.add(extId.c_str(), (std::string("External Iliac Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Pelvis, B::Pelvis, side,
              false, commonId.c_str(), "", commonId.c_str(), 6.5f,
              "external iliac vein from femoral ring");
        b.add(femId.c_str(), (std::string("Femoral Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein,
              sideRegion(side, R::LeftThigh, R::RightThigh), hipBone, side, false,
              extId.c_str(), "capillary.systemic.lower", extId.c_str(), 6.0f,
              "deep femoral vein through thigh");
        b.add(popId.c_str(), (std::string("Popliteal Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein, R::Pelvis, kneeBone, side, false,
              femId.c_str(), "", femId.c_str(), 4.5f,
              "popliteal vein behind knee");
        b.add(sapId.c_str(), (std::string("Great Saphenous Vein ") + key).c_str(),
              K::SystemicVein, L::SystemicVein,
              sideRegion(side, R::LeftLowerLeg, R::RightLowerLeg), ankleBone,
              side, true, femId.c_str(), "", femId.c_str(), 3.0f,
              "superficial great saphenous vein");
    }

    return b.out;
}

const CardiopulmonaryStructure* CardiopulmonaryCatalogue::find(
    const std::vector<CardiopulmonaryStructure>& structures, const char* id) {
    if (!id) return nullptr;
    for (const CardiopulmonaryStructure& s : structures)
        if (s.id == id) return &s;
    return nullptr;
}

int CardiopulmonaryCatalogue::indexOf(
    const std::vector<CardiopulmonaryStructure>& structures, const char* id) {
    if (!id) return -1;
    for (size_t i = 0; i < structures.size(); ++i)
        if (structures[i].id == id) return static_cast<int>(i);
    return -1;
}

bool CardiopulmonaryCatalogue::validate(
    const std::vector<CardiopulmonaryStructure>& structures,
    std::string* error) {
    if (structures.empty()) {
        if (error) *error = "cardiopulmonary catalogue is empty";
        return false;
    }
    std::set<std::string> ids;
    for (const CardiopulmonaryStructure& s : structures) {
        if (!s.valid()) {
            if (error) *error = "invalid cardiopulmonary structure: " + s.id;
            return false;
        }
        if (!ids.insert(s.id).second) {
            if (error) *error = "duplicate cardiopulmonary structure id: " + s.id;
            return false;
        }
    }
    for (const CardiopulmonaryStructure& s : structures) {
        const std::string* refs[] = {&s.parentId, &s.inletId, &s.outletId};
        for (const std::string* ref : refs) {
            if (!ref->empty() && ids.find(*ref) == ids.end()) {
                if (error) *error = "unknown connectivity reference " + *ref +
                                    " from " + s.id;
                return false;
            }
        }
    }
    return true;
}
