#include "src/core/character/DigestiveCatalogue.hpp"

#include <algorithm>
#include <set>
#include <vector>

namespace {

using K = DigestiveStructureKind;
using L = AnatomicalLayer;
using R = CharacterRegion;
using B = CharacterBoneId;

void addTo(std::vector<DigestiveStructure>& out, const char* id,
           const char* name, const char* desc, K kind, L layer, R region,
           B bone, uint32_t side, bool deep, const char* parent,
           const char* inlet, const char* outlet, float wallMm) {
    DigestiveStructure s;
    s.id = id;
    s.displayName = name;
    s.description = desc;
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
}

}  // namespace

std::vector<DigestiveStructure> DigestiveCatalogue::createDefaultHuman() {
    std::vector<DigestiveStructure> v;
    v.reserve(200);
    const B skull = B::Skull, mand = B::Mandible, hyoid = B::Hyoid;
    const B chest = B::Chest, lumbar = B::Lumbar1, pelvis = B::Pelvis;
    const R head = R::Head, mouth = R::Mouth, neck = R::Neck;
    const R thorax = R::Thorax, abdomen = R::Abdomen, pelvisR = R::Pelvis;
    const L oral = L::OralDigestive, sal = L::SalivaryGlands;
    const L phar = L::PharynxEsophagus, stom = L::Stomach;
    const L small = L::SmallIntestine, large = L::LargeIntestine;
    const L liver = L::Liver, bil = L::BiliaryTree, panc = L::Pancreas;
    const L peri = L::PeritoneumMesentery, muc = L::DigestiveMucosa;
    const L flow = L::DigestiveFlow;

    // ── Oral cavity, palate, tongue, gingiva, dentition ────────────────
    addTo(v, "oral.vestibule", "Oral Vestibule",
          "Space between lips/cheeks and dental arches; receives parotid duct openings",
          K::MouthStructure, oral, mouth, mand, 0u, false, "oral.cavity",
          "oral.cavity", "oral.cavity", 2.0f);
    addTo(v, "oral.cavity", "Oral Cavity Proper",
          "Mucosa-lined oral cavity bounded by palate, tongue, floor and dental arches",
          K::MouthStructure, oral, mouth, mand, 0u, false, "oral.vestibule",
          "oral.vestibule", "oropharynx.transition", 3.0f);
    addTo(v, "oral.floor_mouth", "Floor of Mouth",
          "Mucosal floor supporting the tongue and sublingual/submandibular ducts",
          K::MouthStructure, oral, mouth, mand, 0u, false, "oral.cavity",
          "oral.cavity", "oral.cavity", 2.0f);
    addTo(v, "palate.hard", "Hard Palate",
          "Bony anterior palate separating oral and nasal cavities",
          K::PalateStructure, oral, mouth, skull, 0u, false, "oral.cavity",
          "oral.vestibule", "oropharynx.transition", 4.0f);
    addTo(v, "palate.soft", "Soft Palate (Velum)",
          "Mobile fibromuscular posterior palate closing nasopharynx during swallowing",
          K::PalateStructure, oral, mouth, skull, 0u, false, "palate.hard",
          "oral.cavity", "oropharynx.transition", 5.0f);
    addTo(v, "palate.uvula", "Palatine Uvula",
          "Midline soft-palate projection at the oropharyngeal isthmus",
          K::PalateStructure, oral, mouth, skull, 0u, false, "palate.soft",
          "oral.cavity", "oropharynx.transition", 4.0f);
    addTo(v, "tongue.body", "Tongue Body",
          "Mobile anterior two-thirds of intrinsic/extrinsic tongue musculature",
          K::TongueRegion, oral, mouth, hyoid, 0u, false, "tongue.root",
          "oral.cavity", "oropharynx.transition", 0.0f);
    addTo(v, "tongue.root", "Tongue Root",
          "Posterior one-third tongue base facing oropharynx",
          K::TongueRegion, oral, mouth, hyoid, 0u, false, "oral.cavity",
          "oral.cavity", "oropharynx.transition", 0.0f);
    addTo(v, "tongue.apex", "Tongue Apex / Tip",
          "Anterior tapering tip at the incisor region",
          K::TongueRegion, oral, mouth, mand, 0u, false, "tongue.body",
          "oral.cavity", "oral.cavity", 0.0f);
    addTo(v, "tongue.regions", "Tongue Dorsal Regions",
          "Dorsal body, root, apex and lateral margin regions with median sulcus",
          K::TongueRegion, oral, mouth, hyoid, 0u, false, "tongue.body",
          "oral.cavity", "oropharynx.transition", 0.0f);
    addTo(v, "oropharynx.transition", "Oropharyngeal Transition",
          "Oropharyngeal isthmus between oral cavity and oropharynx",
          K::MouthStructure, oral, mouth, hyoid, 0u, false, "oral.cavity",
          "oral.cavity", "pharynx.oropharynx", 3.0f);
    addTo(v, "gingiva.upper", "Upper Gingiva",
          "Maxillary gingival mucosa and alveolar cuff",
          K::Gingiva, L::TeethGums, mouth, skull, 0u, false, "oral.vestibule",
          "oral.vestibule", "oral.cavity", 2.0f);
    addTo(v, "gingiva.lower", "Lower Gingiva",
          "Mandibular gingival mucosa and alveolar cuff",
          K::Gingiva, L::TeethGums, mouth, mand, 0u, false, "oral.vestibule",
          "oral.vestibule", "oral.cavity", 2.0f);

    // 32 individually identified permanent teeth (FDI-style quadrants, 1..8).
    const char* quadrants[4] = {"upper.right", "upper.left", "lower.left",
                                "lower.right"};
    const char* toothNames[8] = {"central incisor", "lateral incisor",
                                 "canine", "first premolar", "second premolar",
                                 "first molar", "second molar", "third molar"};
    const uint32_t toothSides[4] = {2u, 1u, 1u, 2u};
    for (int q = 0; q < 4; ++q) {
        for (int t = 0; t < 8; ++t) {
            const std::string id = std::string("tooth.") + quadrants[q] +
                                   "." + std::to_string(t + 1);
            const std::string name = std::string("Tooth ") +
                quadrants[q] + " " + toothNames[t];
            const std::string desc = std::string("Distinct ") + toothNames[t] +
                " crown/root with enamel, dentin, pulp, cementum and periodontal support";
            addTo(v, id.c_str(), name.c_str(), desc.c_str(), K::ToothGroup,
                  t < 3 ? L::DentalEnamel : (t < 5 ? L::DentalDentin
                                                   : L::DentalPulp),
                  mouth, q < 2 ? skull : mand, toothSides[q], false,
                  q < 2 ? "gingiva.upper" : "gingiva.lower", "oral.vestibule",
                  "oral.cavity", 1.5f);
        }
    }

    // ── Salivary glands, ducts and openings ───────────────────────────
    struct SalSpec { const char* key; const char* name; float x; float y; float z; uint32_t side; };
    const SalSpec glands[] = {
        {"parotid", "Parotid Gland", 0.055f, 1.545f, 0.015f, 0u},
        {"submandibular", "Submandibular Gland", 0.032f, 1.522f, 0.040f, 0u},
        {"sublingual", "Sublingual Gland", 0.014f, 1.528f, 0.050f, 0u}};
    for (const SalSpec& g : glands) {
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const std::string id = std::string("gland.") + g.key + "." +
                                   (left ? "left" : "right");
            const std::string sid = std::string("duct.") + g.key + "." +
                                    (left ? "left" : "right");
            const std::string oid = std::string("opening.") + g.key + "." +
                                    (left ? "left" : "right");
            const float sx = left ? 1.0f : -1.0f;
            (void)sx; (void)g;
            addTo(v, id.c_str(), (std::string(left ? "Left " : "Right ") + g.name).c_str(),
                  "Major salivary gland with acinar lobulation and ductal drainage",
                  K::SalivaryGland, sal, head, mand, left ? 1u : 2u, false,
                  "oral.cavity", "", sid.c_str(), 0.0f);
            addTo(v, sid.c_str(), (std::string(left ? "Left " : "Right ") + g.key +
                                   " duct").c_str(),
                  "Excretory salivary duct carrying secretion to oral cavity",
                  K::SalivaryDuct, sal, head, mand, left ? 1u : 2u, false,
                  id.c_str(), id.c_str(), oid.c_str(), 1.0f);
            addTo(v, oid.c_str(), (std::string(left ? "Left " : "Right ") + g.key +
                                   " duct opening").c_str(),
                  "Mucosal duct opening into the oral cavity/vestibule",
                  K::SalivaryDuct, sal, mouth, mand, left ? 1u : 2u, false,
                  sid.c_str(), sid.c_str(), "oral.cavity", 1.0f);
        }
    }

    // ── Pharynx and oesophagus ────────────────────────────────────────
    addTo(v, "pharynx.nasopharynx", "Nasopharynx",
          "Supra-soft-palate pharyngeal segment posterior to nasal choanae",
          K::PharynxRegion, phar, head, skull, 0u, false, "pharynx.oropharynx",
          "", "pharynx.oropharynx", 4.0f);
    addTo(v, "pharynx.oropharynx", "Oropharynx",
          "Pharyngeal segment posterior to oral cavity between soft palate and epiglottis",
          K::PharynxRegion, phar, neck, hyoid, 0u, false, "oropharynx.transition",
          "oropharynx.transition", "pharynx.laryngopharynx", 5.0f);
    addTo(v, "pharynx.laryngopharynx", "Laryngopharynx (Hypopharynx)",
          "Inferior pharyngeal segment continuing into cervical oesophagus",
          K::PharynxRegion, phar, neck, hyoid, 0u, false, "pharynx.oropharynx",
          "pharynx.oropharynx", "esophagus.cervical", 5.0f);
    const char* constr[3][2] = {{"constrictor.superior", "Superior Pharyngeal Constrictor"},
                                {"constrictor.middle", "Middle Pharyngeal Constrictor"},
                                {"constrictor.inferior", "Inferior Pharyngeal Constrictor"}};
    for (int i = 0; i < 3; ++i)
        addTo(v, constr[i][0], constr[i][1],
              "Pharyngeal constrictor region propelling bolus during swallowing",
              K::PharyngealConstrictor, phar, neck, hyoid, 0u, i == 0,
              "pharynx.oropharynx", "pharynx.oropharynx", "esophagus.cervical",
              4.0f);
    addTo(v, "swallow.pathway", "Swallowing Pathway",
          "Coordinated oral-oropharyngeal-oesophageal bolus route",
          K::PharyngealConstrictor, phar, neck, hyoid, 0u, false,
          "oral.cavity", "oral.cavity", "esophagus.cervical", 0.0f);
    addTo(v, "esophagus.cervical", "Cervical Oesophagus",
          "Oesophagus from cricopharyngeus to thoracic inlet",
          K::EsophagusSegment, phar, neck, hyoid, 0u, false,
          "pharynx.laryngopharynx", "sphincter.upper_esophagus",
          "esophagus.thoracic", 4.0f);
    addTo(v, "esophagus.thoracic", "Thoracic Oesophagus",
          "Posterior-mediastinal oesophagus traversing aortic/bronchial relations",
          K::EsophagusSegment, phar, thorax, chest, 0u, true,
          "esophagus.cervical", "esophagus.cervical", "esophagus.abdominal", 4.0f);
    addTo(v, "esophagus.abdominal", "Abdominal Oesophagus",
          "Short oesophagus below diaphragmatic hiatus to gastric cardia",
          K::EsophagusSegment, phar, abdomen, lumbar, 0u, true,
          "esophagus.thoracic", "hiatus.diaphragmatic", "ge.junction", 4.0f);
    const char* narrow[4][2] = {{"narrowing.cricopharyngeal", "Cricopharyngeal Narrowing"},
                                {"narrowing.aortic", "Aortic Arch Narrowing"},
                                {"narrowing.bronchial", "Left Bronchial Narrowing"},
                                {"narrowing.diaphragmatic", "Diaphragmatic Narrowing"}};
    for (int i = 0; i < 4; ++i)
        addTo(v, narrow[i][0], narrow[i][1],
              "Physiological oesophageal luminal narrowing",
              K::EsophagusSegment, phar, i == 0 ? neck : thorax, chest, 0u, false,
              "esophagus.thoracic", "esophagus.cervical", "esophagus.abdominal",
              3.0f);
    addTo(v, "sphincter.upper_esophagus", "Upper Oesophageal Sphincter",
          "Cricopharyngeal upper sphincter closing the oesophagus at rest",
          K::Sphincter, phar, neck, hyoid, 0u, false, "esophagus.cervical",
          "pharynx.laryngopharynx", "esophagus.cervical", 5.0f);
    addTo(v, "sphincter.lower_esophagus", "Lower Oesophageal Sphincter",
          "Gastro-oesophageal lower sphincter at the diaphragm/cardia",
          K::Sphincter, phar, abdomen, lumbar, 0u, false, "ge.junction",
          "esophagus.abdominal", "stomach.cardia", 5.0f);
    addTo(v, "ge.junction", "Gastro-oesophageal Junction",
          "Squamocolumnar junction where oesophagus enters gastric cardia",
          K::GastroesophagealJunction, phar, abdomen, lumbar, 0u, false,
          "esophagus.abdominal", "esophagus.abdominal", "stomach.cardia", 4.0f);
    addTo(v, "hiatus.diaphragmatic", "Diaphragmatic Oesophageal Hiatus",
          "Passage of oesophagus through the diaphragm at T10 level",
          K::GastroesophagealJunction, phar, abdomen, lumbar, 0u, true,
          "esophagus.thoracic", "esophagus.thoracic", "esophagus.abdominal", 0.0f);

    // ── Stomach ────────────────────────────────────────────────────────
    addTo(v, "stomach.cardia", "Gastric Cardia",
          "Gastro-oesophageal inlet segment of the stomach",
          K::StomachRegion, stom, abdomen, lumbar, 0u, false, "ge.junction",
          "ge.junction", "stomach.fundus", 4.0f);
    addTo(v, "stomach.fundus", "Gastric Fundus",
          "Domed upper-left gastric segment above the cardia",
          K::StomachRegion, stom, abdomen, lumbar, 1u, false, "stomach.cardia",
          "stomach.cardia", "stomach.body", 5.0f);
    addTo(v, "stomach.body", "Gastric Body / Corpus",
          "Main gastric reservoir between fundus and pyloric antrum",
          K::StomachRegion, stom, abdomen, lumbar, 1u, false, "stomach.fundus",
          "stomach.fundus", "stomach.antrum", 6.0f);
    addTo(v, "stomach.antrum", "Pyloric Antrum",
          "Distal gastric mixing chamber narrowing towards the pylorus",
          K::StomachRegion, stom, abdomen, lumbar, 0u, false, "stomach.body",
          "stomach.body", "stomach.pyloric_canal", 6.0f);
    addTo(v, "stomach.pyloric_canal", "Pyloric Canal",
          "Narrow muscular channel leading to the pyloric orifice",
          K::StomachRegion, stom, abdomen, lumbar, 0u, false, "stomach.antrum",
          "stomach.antrum", "stomach.pylorus", 7.0f);
    addTo(v, "stomach.pylorus", "Pylorus",
          "Gastroduodenal junction with thickened pyloric sphincter",
          K::StomachOutlet, stom, abdomen, lumbar, 0u, false, "stomach.pyloric_canal",
          "stomach.pyloric_canal", "duodenum.superior", 8.0f);
    addTo(v, "curvature.lesser", "Lesser Curvature",
          "Medial concave gastric border from cardia to pylorus",
          K::StomachCurvature, stom, abdomen, lumbar, 0u, false, "stomach.body",
          "stomach.cardia", "stomach.pylorus", 3.0f);
    addTo(v, "curvature.greater", "Greater Curvature",
          "Lateral convex gastric border from fundus to pylorus",
          K::StomachCurvature, stom, abdomen, lumbar, 1u, false, "stomach.body",
          "stomach.fundus", "stomach.pylorus", 3.0f);
    addTo(v, "incisure.angular", "Angular Incisure",
          "Notch on the lesser curvature marking body/antrum transition",
          K::StomachCurvature, stom, abdomen, lumbar, 0u, false, "curvature.lesser",
          "stomach.body", "stomach.antrum", 2.0f);
    addTo(v, "rugae.gastric", "Gastric Rugae",
          "Longitudinal mucosal folds of the gastric internal surface",
          K::StomachFold, muc, abdomen, lumbar, 0u, true, "stomach.body",
          "stomach.cardia", "stomach.pylorus", 2.0f);
    addTo(v, "stomach.cavity", "Gastric Cavity / Lumen",
          "Internal gastric lumen bounded by rugal mucosa",
          K::StomachFold, muc, abdomen, lumbar, 0u, true, "rugae.gastric",
          "stomach.cardia", "stomach.pylorus", 0.0f);
    addTo(v, "sphincter.pyloric", "Pyloric Sphincter",
          "Thick circular smooth-muscle sphincter regulating gastric emptying",
          K::Sphincter, stom, abdomen, lumbar, 0u, false, "stomach.pylorus",
          "stomach.pyloric_canal", "duodenum.superior", 7.0f);

    // ── Small intestine ────────────────────────────────────────────────
    addTo(v, "duodenum.superior", "Duodenum, Superior (1st) Part",
          "Duodenal bulb and first part immediately distal to pylorus",
          K::SmallIntestineSegment, small, abdomen, lumbar, 0u, false,
          "stomach.pylorus", "stomach.pylorus", "duodenum.descending", 3.0f);
    addTo(v, "duodenum.descending", "Duodenum, Descending (2nd) Part",
          "Retroperitoneal descending duodenum receiving common bile/pancreatic ducts",
          K::SmallIntestineSegment, small, abdomen, lumbar, 2u, true,
          "duodenum.superior", "duodenum.superior", "duodenum.horizontal", 3.0f);
    addTo(v, "duodenum.horizontal", "Duodenum, Horizontal (3rd) Part",
          "Duodenum crossing the midline anterior to the great vessels",
          K::SmallIntestineSegment, small, abdomen, lumbar, 0u, true,
          "duodenum.descending", "duodenum.descending", "duodenum.ascending", 3.0f);
    addTo(v, "duodenum.ascending", "Duodenum, Ascending (4th) Part",
          "Final ascending duodenal part to the duodenojejunal flexure",
          K::SmallIntestineSegment, small, abdomen, lumbar, 1u, true,
          "duodenum.horizontal", "duodenum.horizontal", "flexure.duodenojejunal", 3.0f);
    addTo(v, "flexure.duodenojejunal", "Duodenojejunal Flexure",
          "Suspensory ligament-supported junction of duodenum and jejunum",
          K::SmallIntestineFlexure, small, abdomen, lumbar, 1u, true,
          "duodenum.ascending", "duodenum.ascending", "jejunum.loops", 0.0f);
    addTo(v, "jejunum.loops", "Jejunum",
          "Mobile upper-left small-intestinal loops with prominent plicae and villi",
          K::SmallIntestineSegment, small, abdomen, lumbar, 1u, false,
          "flexure.duodenojejunal", "flexure.duodenojejunal", "ileum.loops", 3.0f);
    addTo(v, "ileum.loops", "Ileum",
          "Lower-right small-intestinal loops leading to the ileocaecal junction",
          K::SmallIntestineSegment, small, abdomen, lumbar, 2u, false,
          "jejunum.loops", "jejunum.loops", "junction.ileocecal", 3.0f);
    addTo(v, "junction.ileocecal", "Ileocaecal Junction",
          "Ileal entry into the caecum with ileocaecal valve/sphincter",
          K::IleocecalJunction, small, abdomen, lumbar, 2u, false,
          "ileum.loops", "ileum.loops", "colon.cecum", 2.0f);
    addTo(v, "sphincter.ileocecal", "Ileocaecal Sphincter",
          "Muscular ileocaecal valve/sphincter regulating entry into caecum",
          K::Sphincter, L::SmallIntestine, abdomen, lumbar, 2u, false,
          "junction.ileocecal", "ileum.loops", "colon.cecum", 3.0f);
    addTo(v, "plicae.circulares", "Plicae Circulares",
          "Circular folds of small-intestinal mucosa and submucosa",
          K::IntestinalFold, muc, abdomen, lumbar, 0u, true, "jejunum.loops",
          "duodenum.superior", "ileum.loops", 1.0f);
    addTo(v, "villi.intestinal", "Intestinal Villi",
          "Scalable mucosal villous projections increasing absorptive surface",
          K::IntestinalVillus, muc, abdomen, lumbar, 0u, true, "plicae.circulares",
          "jejunum.loops", "ileum.loops", 0.5f);
    addTo(v, "microvilli.intestinal", "Microvilli (Brush Border)",
          "High-detail enterocyte brush-border layer on villus apices",
          K::IntestinalMicrovillus, muc, abdomen, lumbar, 0u, true,
          "villi.intestinal", "jejunum.loops", "ileum.loops", 0.2f);
    addTo(v, "mesentery.root", "Mesenteric Root",
          "Root of the small-intestinal mesentery fan at the posterior wall",
          K::Mesentery, peri, abdomen, lumbar, 0u, true, "peritoneum.parietal",
          "jejunum.loops", "ileum.loops", 0.0f);

    // ── Large intestine ───────────────────────────────────────────────
    addTo(v, "colon.cecum", "Caecum",
          "Blind right-iliac-fossa pouch below the ileocaecal junction",
          K::LargeIntestineSegment, large, abdomen, lumbar, 2u, false,
          "junction.ileocecal", "junction.ileocecal", "colon.ascending", 4.0f);
    addTo(v, "appendix", "Vermiform Appendix",
          "Narrow blind-ending appendix arising from the caecal base",
          K::Appendix, large, abdomen, lumbar, 2u, false, "colon.cecum",
          "colon.cecum", "", 2.0f);
    addTo(v, "colon.ascending", "Ascending Colon",
          "Retroperitoneal ascending colon from caecum to hepatic flexure",
          K::LargeIntestineSegment, large, abdomen, lumbar, 2u, true,
          "colon.cecum", "colon.cecum", "flexure.hepatic", 5.0f);
    addTo(v, "flexure.hepatic", "Hepatic Flexure (Right Colic)",
          "Right-sided bend where ascending colon becomes transverse colon",
          K::ColonFlexure, large, abdomen, lumbar, 2u, true,
          "colon.ascending", "colon.ascending", "colon.transverse", 0.0f);
    addTo(v, "colon.transverse", "Transverse Colon",
          "Mobile transverse colon suspended by transverse mesocolon",
          K::LargeIntestineSegment, large, abdomen, lumbar, 0u, false,
          "flexure.hepatic", "flexure.hepatic", "flexure.splenic", 5.0f);
    addTo(v, "flexure.splenic", "Splenic Flexure (Left Colic)",
          "High left-sided bend beneath the spleen between transverse/descending colon",
          K::ColonFlexure, large, abdomen, lumbar, 1u, true,
          "colon.transverse", "colon.transverse", "colon.descending", 0.0f);
    addTo(v, "colon.descending", "Descending Colon",
          "Retroperitoneal descending colon from splenic flexure to sigmoid",
          K::LargeIntestineSegment, large, abdomen, lumbar, 1u, true,
          "flexure.splenic", "flexure.splenic", "colon.sigmoid", 5.0f);
    addTo(v, "colon.sigmoid", "Sigmoid Colon",
          "Mobile S-shaped pelvic-loop colon on the sigmoid mesocolon",
          K::LargeIntestineSegment, large, pelvisR, pelvis, 1u, false,
          "colon.descending", "colon.descending", "rectum", 5.0f);
    addTo(v, "rectum", "Rectum",
          "Fixed pelvic rectum following the sacral curve to the anal canal",
          K::RectumAnalCanal, large, pelvisR, pelvis, 0u, true,
          "colon.sigmoid", "colon.sigmoid", "anal.canal", 5.0f);
    addTo(v, "anal.canal", "Anal Canal",
          "Terminal digestive canal from anorectal ring to anal verge",
          K::RectumAnalCanal, large, pelvisR, pelvis, 0u, false, "rectum",
          "rectum", "", 4.0f);
    addTo(v, "sphincter.anal_internal", "Internal Anal Sphincter",
          "Involuntary smooth-muscle internal anal sphincter cuff",
          K::AnalSphincter, large, pelvisR, pelvis, 0u, true, "anal.canal",
          "rectum", "anal.canal", 5.0f);
    addTo(v, "sphincter.anal_external", "External Anal Sphincter",
          "Voluntary striated external anal sphincter complex",
          K::AnalSphincter, large, pelvisR, pelvis, 0u, false, "anal.canal",
          "anal.canal", "", 4.0f);
    addTo(v, "haustra.colon", "Colonic Haustra",
          "Sacculations produced by taeniae coli shortening and circular muscle",
          K::Haustrum, large, abdomen, lumbar, 0u, false, "colon.transverse",
          "colon.ascending", "colon.descending", 3.0f);
    const char* taeniae[3][2] = {{"taenia.coli.anterior", "Anterior Taenia Coli"},
                                 {"taenia.coli.mesocolic", "Mesocolic Taenia Coli"},
                                 {"taenia.coli.omental", "Omental Taenia Coli"}};
    for (int i = 0; i < 3; ++i)
        addTo(v, taeniae[i][0], taeniae[i][1],
              "Longitudinal smooth-muscle band producing colonic haustra",
              K::TaeniaColi, large, abdomen, lumbar, 0u, false, "colon.transverse",
              "colon.cecum", "colon.sigmoid", 2.0f);
    addTo(v, "epiploic.appendages", "Appendices Epiploicae",
          "Small fat-filled serosal tags along the colon",
          K::EpiploicAppendage, peri, abdomen, lumbar, 0u, false,
          "colon.transverse", "colon.ascending", "colon.descending", 1.0f);

    // ── Liver and biliary tree ────────────────────────────────────────
    addTo(v, "liver.right_lobe", "Right Hepatic Lobe",
          "Largest liver lobe occupying right upper quadrant under the diaphragm",
          K::LiverLobe, liver, abdomen, lumbar, 2u, false, "liver.left_lobe",
          "liver.porta_hepatis", "liver.left_lobe", 25.0f);
    addTo(v, "liver.left_lobe", "Left Hepatic Lobe",
          "Smaller left lobe extending across midline over stomach",
          K::LiverLobe, liver, abdomen, lumbar, 1u, false, "liver.right_lobe",
          "liver.right_lobe", "liver.porta_hepatis", 20.0f);
    addTo(v, "liver.caudate_lobe", "Caudate Lobe",
          "Posterior visceral lobe between IVC groove and ligamentum venosum",
          K::LiverLobe, liver, abdomen, lumbar, 0u, true, "liver.right_lobe",
          "liver.porta_hepatis", "liver.porta_hepatis", 18.0f);
    addTo(v, "liver.quadrate_lobe", "Quadrate Lobe",
          "Anterior inferior lobe between gallbladder fossa and ligamentum teres",
          K::LiverLobe, liver, abdomen, lumbar, 0u, false, "liver.right_lobe",
          "liver.porta_hepatis", "liver.porta_hepatis", 20.0f);
    addTo(v, "liver.diaphragmatic_surface", "Diaphragmatic Hepatic Surface",
          "Smooth convex superior liver surface against the diaphragm",
          K::LiverSurface, liver, abdomen, lumbar, 0u, false, "liver.right_lobe",
          "liver.porta_hepatis", "liver.porta_hepatis", 1.0f);
    addTo(v, "liver.visceral_surface", "Visceral Hepatic Surface",
          "Inferior/posteroinferior liver surface related to stomach/duodenum/pancreas",
          K::LiverSurface, liver, abdomen, lumbar, 0u, true, "liver.right_lobe",
          "liver.porta_hepatis", "liver.porta_hepatis", 1.0f);
    addTo(v, "liver.porta_hepatis", "Porta Hepatis",
          "Hepatic hilum transmitting portal vein, hepatic artery and bile ducts",
          K::LiverLandmark, liver, abdomen, lumbar, 0u, true, "liver.right_lobe",
          "liver.right_lobe", "duct.common_hepatic", 0.0f);
    addTo(v, "lobule.hepatic", "Hepatic Lobules",
          "Optional high-detail lobular/portal-triad internal hepatic architecture",
          K::HepaticLobule, muc, abdomen, lumbar, 0u, true, "liver.right_lobe",
          "liver.porta_hepatis", "liver.porta_hepatis", 0.5f);
    addTo(v, "duct.hepatic_right", "Right Hepatic Duct",
          "Duct draining right hepatic lobe into the common hepatic duct",
          K::HepaticDuct, bil, abdomen, lumbar, 2u, true, "liver.porta_hepatis",
          "liver.right_lobe", "duct.common_hepatic", 1.0f);
    addTo(v, "duct.hepatic_left", "Left Hepatic Duct",
          "Duct draining left hepatic lobe into the common hepatic duct",
          K::HepaticDuct, bil, abdomen, lumbar, 1u, true, "liver.porta_hepatis",
          "liver.left_lobe", "duct.common_hepatic", 1.0f);
    addTo(v, "duct.common_hepatic", "Common Hepatic Duct",
          "Union of right and left hepatic ducts proximal to cystic duct",
          K::BileDuct, bil, abdomen, lumbar, 0u, true, "liver.porta_hepatis",
          "duct.hepatic_right", "duct.common_bile", 1.0f);
    addTo(v, "gallbladder.fundus", "Gallbladder Fundus",
          "Blind anterior-inferior gallbladder end projecting below liver edge",
          K::GallbladderRegion, bil, abdomen, lumbar, 2u, false, "gallbladder.body",
          "", "gallbladder.body", 2.0f);
    addTo(v, "gallbladder.body", "Gallbladder Body",
          "Main bile-storage segment in the hepatic gallbladder fossa",
          K::GallbladderRegion, bil, abdomen, lumbar, 2u, false, "gallbladder.fundus",
          "gallbladder.fundus", "gallbladder.neck", 2.0f);
    addTo(v, "gallbladder.neck", "Gallbladder Neck",
          "Tapering infundibular neck continuing into the cystic duct",
          K::GallbladderRegion, bil, abdomen, lumbar, 2u, true, "gallbladder.body",
          "gallbladder.body", "duct.cystic", 1.5f);
    addTo(v, "duct.cystic", "Cystic Duct",
          "Tortuous duct draining gallbladder into the common bile duct",
          K::BileDuct, bil, abdomen, lumbar, 2u, true, "gallbladder.neck",
          "gallbladder.neck", "duct.common_bile", 1.0f);
    addTo(v, "duct.common_bile", "Common Bile Duct",
          "Duct formed by cystic and common hepatic ducts descending to duodenum",
          K::BileDuct, bil, abdomen, lumbar, 0u, true, "duct.common_hepatic",
          "duct.common_hepatic", "ampulla.hepatopancreatic", 1.5f);
    addTo(v, "ampulla.hepatopancreatic", "Hepatopancreatic Ampulla (Vater)",
          "Common terminal opening of bile and pancreatic ducts in descending duodenum",
          K::BileDuct, bil, abdomen, lumbar, 0u, true, "duct.common_bile",
          "duct.common_bile", "duodenum.descending", 1.0f);

    // ── Pancreas ──────────────────────────────────────────────────────
    addTo(v, "pancreas.head", "Pancreatic Head",
          "C-shaped head seated in the duodenal loop",
          K::PancreasRegion, panc, abdomen, lumbar, 2u, true, "pancreas.neck",
          "duodenum.descending", "pancreas.neck", 12.0f);
    addTo(v, "pancreas.uncinate", "Uncinate Process",
          "Medial-inferior hook extending behind mesenteric vessels",
          K::PancreasRegion, panc, abdomen, lumbar, 2u, true, "pancreas.head",
          "pancreas.head", "pancreas.head", 8.0f);
    addTo(v, "pancreas.neck", "Pancreatic Neck",
          "Constricted segment over superior mesenteric vessels",
          K::PancreasRegion, panc, abdomen, lumbar, 0u, true, "pancreas.head",
          "pancreas.head", "pancreas.body", 10.0f);
    addTo(v, "pancreas.body", "Pancreatic Body",
          "Elongated transverse glandular body across the posterior abdomen",
          K::PancreasRegion, panc, abdomen, lumbar, 0u, true, "pancreas.neck",
          "pancreas.neck", "pancreas.tail", 10.0f);
    addTo(v, "pancreas.tail", "Pancreatic Tail",
          "Tapering left extremity related to the splenic region",
          K::PancreasRegion, panc, abdomen, lumbar, 1u, true, "pancreas.body",
          "pancreas.body", "duct.pancreatic_main", 8.0f);
    addTo(v, "duct.pancreatic_main", "Main Pancreatic Duct (Wirsung)",
          "Central duct draining tail/body/head into the hepatopancreatic ampulla",
          K::PancreaticDuct, panc, abdomen, lumbar, 0u, true, "pancreas.body",
          "pancreas.tail", "ampulla.hepatopancreatic", 2.0f);
    addTo(v, "duct.pancreatic_accessory", "Accessory Pancreatic Duct (Santorini)",
          "Optional accessory duct draining the pancreatic head to the duodenum",
          K::PancreaticDuct, panc, abdomen, lumbar, 2u, true, "pancreas.head",
          "pancreas.head", "duodenum.descending", 1.5f);

    // ── Peritoneum, mesenteries and spaces ────────────────────────────
    addTo(v, "peritoneum.parietal", "Parietal Peritoneum",
          "Serous membrane lining the abdominal/pelvic walls",
          K::PeritoneumMembrane, L::PeritoneumParietal, abdomen, lumbar, 0u, false, "",
          "", "peritoneum.visceral", 1.0f);
    addTo(v, "peritoneum.visceral", "Visceral Peritoneum",
          "Serous layer reflected over abdominal viscera",
          K::PeritoneumMembrane, L::PeritoneumParietal, abdomen, lumbar, 0u, true,
          "peritoneum.parietal", "liver.visceral_surface", "stomach.body", 0.5f);
    addTo(v, "omentum.greater", "Greater Omentum",
          "Four-layered peritoneal/fat apron hanging from greater curvature over intestines",
          K::Omentum, peri, abdomen, lumbar, 0u, false, "curvature.greater",
          "curvature.greater", "colon.transverse", 3.0f);
    addTo(v, "omentum.lesser", "Lesser Omentum",
          "Peritoneal fold between liver porta and lesser curvature/duodenum",
          K::Omentum, peri, abdomen, lumbar, 0u, false, "liver.porta_hepatis",
          "liver.porta_hepatis", "curvature.lesser", 2.0f);
    addTo(v, "ligament.hepatogastric", "Hepatogastric Ligament",
          "Membranous part of lesser omentum between liver and lesser curvature",
          K::Omentum, peri, abdomen, lumbar, 0u, false, "omentum.lesser",
          "liver.left_lobe", "curvature.lesser", 1.5f);
    addTo(v, "ligament.hepatoduodenal", "Hepatoduodenal Ligament",
          "Free lesser-omental edge carrying portal triad to duodenum",
          K::Omentum, peri, abdomen, lumbar, 0u, true, "omentum.lesser",
          "liver.porta_hepatis", "duodenum.superior", 2.0f);
    addTo(v, "mesentery.proper", "Mesentery Proper",
          "Fan-shaped small-intestinal mesentery suspending jejunum and ileum",
          K::Mesentery, peri, abdomen, lumbar, 0u, true, "mesentery.root",
          "duodenum.ascending", "junction.ileocecal", 2.0f);
    addTo(v, "mesocolon.transverse", "Transverse Mesocolon",
          "Broad mesentery suspending the transverse colon",
          K::Mesentery, peri, abdomen, lumbar, 0u, false, "colon.transverse",
          "flexure.hepatic", "flexure.splenic", 2.0f);
    addTo(v, "mesocolon.sigmoid", "Sigmoid Mesocolon",
          "Inverted-V mesentery supporting the sigmoid colon",
          K::Mesentery, peri, pelvisR, pelvis, 1u, false, "colon.sigmoid",
          "colon.descending", "rectum", 2.0f);
    addTo(v, "mesoappendix", "Mesoappendix",
          "Small mesentery enclosing the appendicular vessels",
          K::Mesentery, peri, abdomen, lumbar, 2u, false, "appendix",
          "colon.cecum", "appendix", 1.0f);
    addTo(v, "ligament.falciform", "Falciform Ligament",
          "Anterior peritoneal fold attaching liver to anterior abdominal wall",
          K::Mesentery, peri, abdomen, lumbar, 0u, false, "peritoneum.parietal",
          "peritoneum.parietal", "liver.right_lobe", 2.0f);
    addTo(v, "space.lesser_sac", "Lesser Peritoneal Sac (Omental Bursa)",
          "Peritoneal recess behind stomach and lesser omentum",
          K::PeritonealSpace, peri, abdomen, lumbar, 0u, true, "omentum.lesser",
          "omentum.lesser", "stomach.body", 0.0f);
    addTo(v, "space.greater_sac", "Greater Peritoneal Sac",
          "Main peritoneal cavity surrounding small intestine and stomach",
          K::PeritonealSpace, peri, abdomen, lumbar, 0u, false,
          "peritoneum.parietal", "mesentery.root", "mesentery.proper", 0.0f);
    addTo(v, "space.subphrenic", "Right Subphrenic Space",
          "Peritoneal recess between diaphragm and right hepatic lobe",
          K::PeritonealSpace, peri, abdomen, lumbar, 2u, false, "space.greater_sac",
          "peritoneum.parietal", "liver.diaphragmatic_surface", 0.0f);
    addTo(v, "space.subhepatic", "Subhepatic Space (Morison Pouch)",
          "Peritoneal recess between liver and right colic flexure/kidney region",
          K::PeritonealSpace, peri, abdomen, lumbar, 2u, true, "space.greater_sac",
          "liver.visceral_surface", "colon.ascending", 0.0f);
    addTo(v, "recess.paracolic", "Paracolic Gutters",
          "Lateral peritoneal gutters beside ascending/descending colon",
          K::PeritonealSpace, peri, abdomen, lumbar, 0u, false, "space.greater_sac",
          "flexure.hepatic", "colon.sigmoid", 0.0f);

    // ── Digestive process flow stages ────────────────────────────────
    const char* flowDefs[8][4] = {
        {"flow.oral_bolus", "Oral Food Bolus Stage",
         "Mastication/salivary mixing and oral bolus formation",
         "oral.cavity"},
        {"flow.esophageal_bolus", "Oesophageal Bolus Stage",
         "Peristaltic swallowing wave carries bolus through oesophagus",
         "esophagus.thoracic"},
        {"flow.gastric_chyme", "Gastric Chyme Mixing Stage",
         "Gastric rugal mixing and pyloric emptying of chyme",
         "stomach.body"},
        {"flow.intestinal_chyme", "Small-Intestinal Chyme Stage",
         "Duodenal/jejunal/ileal transit with fold/villus absorption surface",
         "jejunum.loops"},
        {"flow.colonic_contents", "Colonic Contents Stage",
         "Haustral progression and water absorption through colon/rectum",
         "colon.transverse"},
        {"flow.bile", "Bile Pathway Stage",
         "Hepatic lobule -> hepatic ducts -> gallbladder/cystic -> common bile duct -> ampulla",
         "duct.common_bile"},
        {"flow.pancreatic", "Pancreatic Pathway Stage",
         "Pancreatic acinar drainage along main/accessory ducts to duodenum",
         "duct.pancreatic_main"},
        {"flow.absorption", "Absorption / Nutrient Flow Indicators",
         "Illustrative mucosal-absorption markers in small-intestinal loops",
         "jejunum.loops"}};
    for (int i = 0; i < 8; ++i)
        addTo(v, flowDefs[i][0], flowDefs[i][1], flowDefs[i][2],
              K::DigestiveFlowStage, flow, i < 2 ? mouth : abdomen,
              i < 2 ? skull : lumbar, 0u, false, flowDefs[i][3],
              flowDefs[i][3], flowDefs[i][3], 0.0f);
    return v;
}

const DigestiveStructure* DigestiveCatalogue::find(
    const std::vector<DigestiveStructure>& structures, const char* id) {
    if (!id) return nullptr;
    for (const DigestiveStructure& s : structures)
        if (s.id == id) return &s;
    return nullptr;
}

int DigestiveCatalogue::indexOf(
    const std::vector<DigestiveStructure>& structures, const char* id) {
    if (!id) return -1;
    for (size_t i = 0; i < structures.size(); ++i)
        if (structures[i].id == id) return static_cast<int>(i);
    return -1;
}

bool DigestiveCatalogue::validate(
    const std::vector<DigestiveStructure>& structures, std::string* error) {
    std::set<std::string> ids;
    for (const DigestiveStructure& s : structures) {
        if (!s.valid()) {
            if (error) *error = "invalid digestive structure: " + s.id;
            return false;
        }
        if (!ids.insert(s.id).second) {
            if (error) *error = "duplicate digestive id: " + s.id;
            return false;
        }
    }
    for (const DigestiveStructure& s : structures) {
        auto checkRef = [&](const std::string& ref, const char* what) {
            if (!ref.empty() && ids.find(ref) == ids.end()) {
                if (error) *error = "unknown " + std::string(what) + " '" + ref +
                                    "' referenced by '" + s.id + "'";
                return false;
            }
            return true;
        };
        if (!checkRef(s.parentId, "parent") ||
            !checkRef(s.inletId, "inlet") ||
            !checkRef(s.outletId, "outlet"))
            return false;
    }
    return true;
}
