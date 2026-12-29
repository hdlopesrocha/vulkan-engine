#pragma once

// Compact language-independent vocal-tract configuration. All dimensions are
// normalized [0,1] (except documented neutral tone where noted) and can be
// interpolated directly for gesture/coarticulation trajectories:
//   tongueHeight: 0 low .. 1 high (tongue body)
//   tongueBackness: 0 front .. 1 back (tongue body)
//   tongueTip: 0 retracted .. 1 advanced (alveolar/dental tip gesture)
//   tongueBlade: 0 retracted .. 1 advanced (postalveolar/palatal blade)
//   lipRounding: 0 spread .. 1 rounded
//   lipProtrusion: 0 retracted .. 1 protruded
//   jawOpen: 0 closed .. 1 wide open
//   velum: 0 oral .. 1 full nasal coupling
//   constrictionLocation: 0 glottal, .25 velar, .45 postalveolar/palatal,
//     .60 alveolar, .75 dental, .88 labiodental, 1.0 bilabial
//   constrictionDegree: 0 open .. 1 complete closure/narrowest constriction
//   sibilance: 0 non-sibilant .. 1 sibilant/strident source
//   lateral: 0 central .. 1 lateral (L)
//   rhotic: 0 non-rhotic .. 1 rhotic (ER/R)
struct ArticulatoryTarget {
    float tongueHeight = 0.5f;
    float tongueBackness = 0.5f;
    float tongueTip = 0.5f;
    float tongueBlade = 0.5f;
    float lipRounding = 0.0f;
    float lipProtrusion = 0.0f;
    float jawOpen = 0.3f;
    float velum = 0.0f;
    float constrictionLocation = 0.5f;
    float constrictionDegree = 0.05f;
    float sibilance = 0.0f;
    float lateral = 0.0f;
    float rhotic = 0.0f;

    void sanitize();
    bool valid() const;
    static ArticulatoryTarget interpolate(const ArticulatoryTarget& a,
                                          const ArticulatoryTarget& b,
                                          float t);
    float distanceTo(const ArticulatoryTarget& other) const;
};
