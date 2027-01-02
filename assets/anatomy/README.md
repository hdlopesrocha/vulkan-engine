# Population reference profile datasets

This folder holds compact, traceable summary statistics derived from real
public anthropometric data for the optional Human Biological Diversity
reference-profile layer (`src/core/character/ReferenceDataset*`,
`IndividualVariationGenerator`). Datasets are statistical samples, not
identity or ethnicity presets; the engine never infers ancestry from anatomy.

## Included datasets

| File | Id / version | Source sample | Licence |
|---|---|---|---|
| `reference/ansur2-male.json` | `ansur2-male` / `1.0.0` | ANSUR II 2012 U.S. Army male working database (n = 4,082), Gordon et al., NATICK/TR-15/007 | Public domain (U.S. Government work; unlimited public release) |
| `reference/ansur2-female.json` | `ansur2-female` / `1.0.0` | ANSUR II 2012 U.S. Army female working database (n = 1,986), Gordon et al., NATICK/TR-15/007 | Public domain (U.S. Government work; unlimited public release) |

Primary source files (retrieved 2 January 2027):

- <https://tools.openlab.psu.edu/publicData/ANSUR_II_MALE_Public.csv> (SHA-256 in dataset metadata)
- <https://tools.openlab.psu.edu/publicData/ANSUR_II_FEMALE_Public.csv> (SHA-256 in dataset metadata)
- Reference report: Gordon, C.C., Blackwell, C.L., Bradtmiller, B., et al.
  (2014), *2012 Anthropometric Survey of U.S. Army Personnel: Methods and
  Summary Statistics*, Technical Report NATICK/TR-15/007, U.S. Army NSRDEC.

The JSON files are derived, not raw data: `scripts/generate_ansur_reference.py`
reads the two public CSVs and writes 20 SI trait distributions (mean, SD,
observed range, quantiles where empirical) plus a 20x20 Pearson correlation
matrix. No missing value is imputed and no statistic is hand-edited. The
metadata inside each JSON records citation, institution, year, retrieval
date, source URL + SHA-256, cohort/age/sex/sampling description, units,
conversions, licence and limitations.

Each cohort is representative only of the 2012 U.S. Army working database;
do not pool the two sex-stratified datasets. The surveys contain no skin,
dermatological, skeletal-angle or body-composition depot measurements, so
those profile parameters remain explicit engine fallbacks/unsupported rather
than fabricated population values.

Loading is deterministic (`ReferenceDatasetLibrary::loadBuiltIn()` reads
`assets/anatomy/reference/*.json` sorted by path and validates every dataset);
runtime requires no network or downloaded data beyond the staged JSON files.
