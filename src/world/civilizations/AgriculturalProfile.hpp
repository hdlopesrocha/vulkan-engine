#pragma once

#include <string>
#include <vector>

// Resolved historical agricultural system and regional landscape template.
struct AgriculturalProfile {
    std::string systemId;
    std::string systemName;
    std::string regionId;
    std::string periodId;
    std::string terrainType = "plain";
    std::string defaultSeason = "summer";
    std::string houseStyleId = "portuguese-vernacular";
    std::string houseTypologyId = "farmhouse";
    std::vector<std::string> cultureIds;
    std::vector<std::string> cropIds;
    std::vector<std::string> practiceIds;
    std::vector<std::string> rotationPatterns;
    std::vector<std::string> fieldLayouts;
    std::vector<std::string> irrigationMethods;
    std::vector<std::string> livestockSpecies;
    std::vector<std::string> ruralTypologyIds;
    std::vector<std::string> provenance;
    std::vector<std::string> warnings;
    float widthMin = 60.0f, widthMax = 90.0f;
    float depthMin = 45.0f, depthMax = 70.0f;
    float defaultSlopeDeg = 3.0f;
    bool terraced = false;
    bool vineyardDominant = false;
    bool oliveDominant = false;
    bool orchardDominant = false;
    bool cerealDominant = false;
    bool montado = false;
    bool openField = false;
    bool stripFields = false;
    bool irrigated = false;
    bool alluvial = false;
    bool smallholder = false;
    bool pastureDominant = false;
    bool volcanic = false;
    bool romanEstate = false;
    bool medievalOpenField = false;
    bool huerta = false;
    bool addEspigueiro = false;
    bool addEira = false;
    bool addLagares = false;
    bool addAdega = false;
    bool addPombal = false;
    bool addMill = false;
    bool addWaterMill = false;
    bool addWindMill = false;
    bool addLevadas = false;
    bool addAcequias = false;
    bool addCorkOak = false;
    bool addDovecote = false;
    int defaultRotationGroups = 2;
    float targetCropDensity = 0.6f;
};
