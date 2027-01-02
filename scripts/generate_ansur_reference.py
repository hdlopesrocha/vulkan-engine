#!/usr/bin/env python3
"""Generate compact reference-profile datasets from the public ANSUR II CSVs.

Source data: 2012 US Army Anthropometric Survey (ANSUR II) working databases,
Gordon et al. (2014), NATICK/TR-15/007, U.S. Army NSRDEC, approved for public
release / distribution unlimited. CSVs:
  https://tools.openlab.psu.edu/publicData/ANSUR_II_MALE_Public.csv
  https://tools.openlab.psu.edu/publicData/ANSUR_II_FEMALE_Public.csv

Only measured dimensions are read (demographic race/ethnicity columns are never
used). SI conversion: mm -> m; weight in the public CSV is stored in hectograms
despite the "weightkg" name, so kg = value / 10. Derived traits:
  ribcageLength    = suprasternaleheight - tenthribheight  (vertical thoracic
                     span; ANSUR also lists D29 "Thigh Link" = trochanterion
                     height - lateral femoral epicondyle height)
  thighLinkLength  = trochanterionheight - lateralfemoralepicondyleheight
  bmiKgM2          = (weightkg / 10) / (stature / 1000)^2

Usage:
  python3 scripts/generate_ansur_reference.py --male <male.csv> \
      --female <female.csv> --out-dir assets/anatomy/reference
"""
import argparse
import csv
import hashlib
import json
import statistics
from pathlib import Path

import numpy as np

TRAITS = [
    # id, unit, measurement definition, distribution type
    ("stature", "m", "Stature, standing height from floor to vertex (ANSUR 75).", "normal"),
    ("biacromialBreadth", "m", "Bi-acromial breadth, straight-line distance between right and left acromion landmarks (ANSUR 8).", "normal"),
    ("chestBreadth", "m", "Chest breadth, transverse breadth of the thorax at the chest level (ANSUR 24).", "normal"),
    ("chestDepth", "m", "Chest depth, anteroposterior depth of the torso at the chest level (ANSUR 25).", "empiricalQuantile"),
    ("waistBreadth", "m", "Waist breadth, transverse breadth at the waist/omphalion level (ANSUR 87).", "empiricalQuantile"),
    ("waistDepth", "m", "Waist depth, anteroposterior depth at the waist/omphalion level (ANSUR 88).", "empiricalQuantile"),
    ("hipBreadth", "m", "Hip breadth, maximum breadth across the hips/buttocks (ANSUR 50).", "empiricalQuantile"),
    ("bicristalBreadth", "m", "Bi-cristal (bi-iliac) breadth between right and left iliocristale landmarks (ANSUR 10).", "normal"),
    ("ribcageLength", "m", "Derived vertical thoracic span: suprasternale height (ANSUR 77) minus tenth-rib height (ANSUR 78).", "normal"),
    ("shoulderElbowLength", "m", "Shoulder-elbow length, acromion to radiale surface distance (ANSUR 69).", "normal"),
    ("forearmLength", "m", "Radiale-stylion length, radial head to wrist stylion surface distance (ANSUR 67).", "bounded"),
    ("handLength", "m", "Hand length, wrist crease to middle fingertip (ANSUR 44).", "bounded"),
    ("thighLinkLength", "m", "ANSUR derived thigh link D29: trochanterion height (ANSUR 83) minus lateral femoral epicondyle height (ANSUR 59).", "bounded"),
    ("tibialHeight", "m", "Tibial height, floor to tibiale (knee joint line) standing height (ANSUR 81).", "normal"),
    ("footLength", "m", "Foot length, heel to longest toe (ANSUR 36).", "bounded"),
    ("headBreadth", "m", "Head breadth, maximum transverse breadth of the head above the ears (ANSUR 45).", "bounded"),
    ("headLength", "m", "Head length, glabella to opisthocranion (ANSUR 47).", "normal"),
    ("bizygomaticBreadth", "m", "Bi-zygomatic breadth, maximum breadth across the zygomatic arches (ANSUR 16).", "normal"),
    ("facialHeight", "m", "Menton-sellion facial length, menton to sellion (ANSUR 61).", "bounded"),
    ("bmiKgM2", "kg/m^2", "Derived body mass index from measured mass (weightkg/10) and stature (mm/1000).", "empiricalQuantile"),
]

PROBABILITIES = (
    [0.0, 0.005]
    + [round(0.01 * i, 2) for i in range(1, 100)]
    + [0.995, 1.0]
)


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def extract_rows(path):
    rows = []
    with open(path, encoding="latin-1", newline="") as handle:
        for row in csv.DictReader(handle):
            rows.append(row)
    return rows


def trait_vector(rows):
    columns = {trait[0]: [] for trait in TRAITS}
    for row in rows:
        stature = float(row["stature"]) / 1000.0
        for trait_id in columns:
            if trait_id == "stature":
                value = stature
            elif trait_id == "ribcageLength":
                value = (
                    float(row["suprasternaleheight"])
                    - float(row["tenthribheight"])
                ) / 1000.0
            elif trait_id == "thighLinkLength":
                value = (
                    float(row["trochanterionheight"])
                    - float(row["lateralfemoralepicondyleheight"])
                ) / 1000.0
            elif trait_id == "bmiKgM2":
                weight_kg = float(row["weightkg"]) / 10.0
                value = weight_kg / (stature * stature)
            else:
                csv_name = {
                    "biacromialBreadth": "biacromialbreadth",
                    "chestBreadth": "chestbreadth",
                    "chestDepth": "chestdepth",
                    "waistBreadth": "waistbreadth",
                    "waistDepth": "waistdepth",
                    "hipBreadth": "hipbreadth",
                    "bicristalBreadth": "bicristalbreadth",
                    "shoulderElbowLength": "shoulderelbowlength",
                    "forearmLength": "radialestylionlength",
                    "handLength": "handlength",
                    "tibialHeight": "tibialheight",
                    "footLength": "footlength",
                    "headBreadth": "headbreadth",
                    "headLength": "headlength",
                    "bizygomaticBreadth": "bizygomaticbreadth",
                    "facialHeight": "mentonsellionlength",
                }[trait_id]
                value = float(row[csv_name]) / 1000.0
            columns[trait_id].append(value)
    return columns


def build_dataset(sex, path, other_sex):
    rows = extract_rows(path)
    columns = trait_vector(rows)
    ages = [float(row["Age"]) for row in rows]
    # Validate complete numeric data for the selected traits.
    for trait_id, values in columns.items():
        assert len(values) == len(rows), (sex, trait_id)
        assert all(np.isfinite(values))

    trait_entries = []
    for trait_id, unit, definition, distribution_type in TRAITS:
        values = np.array(columns[trait_id], dtype=np.float64)
        entry = {
            "id": trait_id,
            "unit": unit,
            "definition": definition,
            "distribution": {
                "type": distribution_type,
                "mean": round(float(np.mean(values)), 6),
                "sd": round(float(np.std(values, ddof=1)), 6),
                "minObserved": round(float(np.min(values)), 6),
                "maxObserved": round(float(np.max(values)), 6),
                "sampleSize": int(len(values)),
            },
        }
        if distribution_type == "empiricalQuantile":
            quantiles = []
            for p in PROBABILITIES:
                q = float(np.quantile(values, p, method="linear"))
                quantiles.append([round(float(p), 3), round(q, 6)])
            # Guarantee monotone non-decreasing values after rounding.
            for i in range(1, len(quantiles)):
                if quantiles[i][1] < quantiles[i - 1][1]:
                    quantiles[i][1] = quantiles[i - 1][1]
            entry["distribution"]["quantiles"] = quantiles
        trait_entries.append(entry)

    matrix = np.corrcoef(
        np.array([columns[trait[0]] for trait in TRAITS], dtype=np.float64)
    )
    correlations = {
        "kind": "pearson",
        "samplingModel": "gaussianCopulaLatent",
        "parameters": [trait[0] for trait in TRAITS],
        "matrix": [
            [round(float(matrix[i, j]), 6) for j in range(len(TRAITS))]
            for i in range(len(TRAITS))
        ],
    }

    source_hash = sha256(path)
    dataset = {
        "schemaVersion": 1,
        "id": "ansur2-" + sex,
        "displayName": "ANSUR II 2012 US Army "
        + ("Male" if sex == "male" else "Female")
        + " Working Database",
        "version": "1.0.0",
        "description": "Compact derived summary statistics of the 2012 US Army "
        "Anthropometric Survey (ANSUR II) "
        + sex
        + " working database. Each cohort is a documented military sample, "
        "not a civilian population or an ethnicity preset.",
        "citation": "Gordon, C.C., Blackwell, C.L., Bradtmiller, B., Parham, J.L., "
        "Barrientos, P., Paquette, S.P., Corner, B.D., Carson, J.M., Venezia, J.C., "
        "Rockwell, B.M., Mucher, M., and Kristensen, S. (2014). 2012 Anthropometric "
        "Survey of U.S. Army Personnel: Methods and Summary Statistics. "
        "Technical Report NATICK/TR-15/007. U.S. Army NSRDEC, Natick, MA.",
        "institution": "U.S. Army Natick Soldier Research, Development and Engineering Center (NSRDEC)",
        "year": 2014,
        "url": "https://tools.openlab.psu.edu/publicData/ANSUR_II_"
        + sex.upper()
        + "_Public.csv",
        "doi": "",
        "licence": "Public domain (U.S. Government work); approved for public "
        "release, distribution unlimited",
        "licenceUrl": "https://ph.health.mil/topics/workplacehealth/ergo/Pages/Anthropometric-Database.aspx",
        "retrievalDate": "2027-01-02",
        "sourceFiles": [
            {
                "name": "ANSUR_II_" + sex.upper() + "_Public.csv",
                "url": "https://tools.openlab.psu.edu/publicData/ANSUR_II_"
                + sex.upper()
                + "_Public.csv",
                "sha256": source_hash,
            }
        ],
        "cohort": {
            "description": "ANSUR II 2012 "
            + sex
            + " working database: Active Duty, National Guard and Army Reserve "
            "U.S. Army personnel measured October 2010 - April 2012, stratified "
            "to the Total Army at the 30 September 2011 DMDC census midpoint.",
            "sampleSize": int(len(rows)),
            "sex": sex,
            "ageMinYears": round(float(min(ages)), 2),
            "ageMaxYears": round(float(max(ages)), 2),
            "ageMeanYears": round(float(statistics.mean(ages)), 2),
            "geographicScope": "U.S. Army installations (continental U.S. and overseas)",
            "representativeness": "Representative of the 2012 U.S. Army Total Force "
            "working database only; not representative of the U.S. civilian "
            "population, later Army cohorts, or other national populations. "
            "Male and female working databases must not be pooled.",
        },
        "units": "SI: metres for lengths (converted from ANSUR millimetres by /1000); kg/m^2 for BMI.",
        "provenance": "Generated by scripts/generate_ansur_reference.py from the public "
        "ANSUR II CSV whose SHA-256 is recorded in sourceFiles; no values were "
        "imputed, smoothed, or manually edited. Quantiles use linear interpolation "
        "at the stored probability grid; correlations are sample Pearson product-"
        "moment correlations of the listed 20 traits.",
        "conversions": "ANSUR lengths mm -> m (/1000). CSV weightkg is hectograms -> "
        "kg (/10). ribcageLength = suprasternaleheight - tenthribheight; "
        "thighLinkLength = trochanterionheight - lateralfemoralepicondyleheight; "
        "bmiKgM2 = kg / m^2.",
        "limitations": [
            "U.S. Army military sample (ages 17-58, fitness and entry standards apply); not a civilian or global reference.",
            "No skin, craniofacial soft-tissue, skeletal-angle, joint, brain-volume, or body-composition depot measurements are included in ANSUR II.",
            "Surface segment measures (shoulder-elbow, radiale-stylion, thigh link) are surrogates for bone lengths, not radiographs.",
            "Correlations are pairwise complete-data Pearson estimates; covariance matrices are not stored separately because traits use different units.",
            "Reference cohorts are statistical samples only; no ethnicity/race column is used and no identity is inferred.",
        ],
        "traits": trait_entries,
        "correlations": correlations,
    }
    return dataset


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--male", required=True)
    parser.add_argument("--female", required=True)
    parser.add_argument("--out-dir", required=True)
    args = parser.parse_args()
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    for sex, path in (("male", args.male), ("female", args.female)):
        dataset = build_dataset(sex, path, None)
        output = out_dir / ("ansur2-" + sex + ".json")
        with open(output, "w", encoding="utf-8") as handle:
            json.dump(dataset, handle, indent=2, ensure_ascii=False)
            handle.write("\n")
        print("wrote", output)


if __name__ == "__main__":
    main()
