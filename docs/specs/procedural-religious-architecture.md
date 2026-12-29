# Procedural religious architecture (phase 4)

Vulkan-free subsystem under `src/world/civilizations/` extending the shared
architectural component kit and historical database to complete religious
buildings: rural chapels, parish churches, Romanesque/Gothic/Manueline/
Baroque churches, cathedrals, basilicas, Orthodox cross-in-square churches,
Mudéjar/Islamic and synagogue buildings, Italian Renaissance dome churches
and monasteries/convents/abbeys with cloisters and monastic ranges.

## Typologies and traditions

Typology, religious tradition, architectural style, period, region and
cultural influence are independent inputs resolved through
`HistoricalDatabase` and `ReligiousStyleCatalog`. `ReligiousBuildingConfig`
selects typology (`rural-chapel`, `parish-church`, `cathedral`, `basilica`,
`monastery`, `convent`, `abbey`, `pilgrimage-church`, `collegiate-church`,
`orthodox-church`, `mosque`, `synagogue`), tradition (`Catholic`, `Orthodox`,
`Protestant`, `Islamic`, `Jewish`), style/region/period/year; overrides cover
towers, nave bays, aisles, transept, choir, dome, monastery/cloister, crypt,
width/length/nave height, decoration density and detail level.

## Architectural generation

`ReligiousBuildingGenerator` builds foundations/plinth/floors; west façade,
nave walls, arcade piers/walls, aisle outer walls with lower lean-to roofs;
transept arms/roof; east apse with ambulatory columns/ring when appropriate;
main gable roof, vault ceilings/ribs (barrel, groin, rib, star, artesonado),
domes (drum, cornice, ellipsoid shell, lantern/cross); west portal with
archivolt/jambs/tympanum/finials and timber doors; rose window with cut,
glass disc, spokes/tracery; stained/pointed windows along nave, aisles,
clerestory and transept; bell towers/bell gables/minarets; buttresses and
flying buttresses for Gothic profiles; altars with dais, altar table,
retable, columns, pediment, crucifix and azulejo wainscot for Portuguese
Baroque/Manueline; choir stalls; side altars in aisles; pulpit; pews;
baptismal font; crypt; sacristy; Orthodox crossing piers + iconostasis
(screen, royal doors, icon panels); mosque hypostyle columns/arches, mihrab
niche, minbar, minaret and sahn courtyard with fountain; synagogue bimah,
Torah ark, gallery and benches; monasteries add a cloister (four walkways,
arcades, garth garden beds, central well, lean-to roofs) and ranges
(dormitory, refectory with tables/benches, chapter house, library,
kitchen with chimney, cellar/storage).

## Validation

`ReligiousArchitectureValidator` checks primitive/bounds validity, main
walls/roof/floor presence, main roof coverage/support over the nave, opening
validity and wall cuts, room validity/non-overlap (tower rooms exempt),
profile feature requirements (dome, flying buttresses, buttresses, rose
window, glazing, cloister, monastic ranges, iconostasis, minaret, bimah,
pointed/horseshoe arches, Manueline portal), nave/altar/sanctuary presence,
style/region/year compatibility, material availability windows, anachronism,
typology-style links, Orthodox dome and Islamic minaret consistency, and
provenance.

## Lab and integration

`ReligiousLabRecipe` / `ReligiousLabScene` mirror the residential lab:
`sceneConfiguration.religiousLab` entries are generated, translated
side-by-side, merged with a ground slab, exported as one `.vkmodel` and
stamped through `ModelDocument::stamp()` into the opaque layer.
`assets/scenes/religious-architecture-lab.vkscene` is wired through
`SceneDocumentScene` (`sceneKind: "religious-architecture-lab"`) and compares
Portuguese Romanesque, Portuguese Baroque, French Gothic cathedral and
Byzantine church configurations.

## Tests and limitations

`scripts/test_religious_architecture.sh` / `tests/religious_architecture_test.cpp`
(CPU only, 118 checks, 0 failures): Portuguese Romanesque rural church,
Portuguese Gothic church, Manueline monastery, Portuguese Baroque church,
French Gothic cathedral, Byzantine/Orthodox church, Spanish Mudéjar church,
Italian Renaissance basilica, Cistercian medieval monastery, plus chapel,
mosque and synagogue smoke tests, deterministic seed variation and
`.vkmodel` export checks. Limitations: decorative sculpture, fresco/mosaic
imagery, exact vault curvature and organ pipes are approximated by SDF
primitives; interactive ImGui widgets/GPU captures remain deferred to the
shared build follow-up.
