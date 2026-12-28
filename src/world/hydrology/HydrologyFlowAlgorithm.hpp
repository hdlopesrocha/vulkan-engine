#pragma once

// Terrain-derived flow-routing model used by HydrologyField.
// D8 routes every cell's full accumulation to the steepest downhill neighbour;
// Mfd (multiple flow direction) splits accumulation among all downhill
// neighbours with weights slope^exponent while retaining the steepest
// neighbour as the dominant direction for network extraction.
enum class HydrologyFlowAlgorithm : unsigned char {
    D8 = 0,
    Mfd = 1,
    Count
};

const char* hydrologyFlowAlgorithmName(HydrologyFlowAlgorithm value);
bool hydrologyFlowAlgorithmFromName(const char* name,
                                    HydrologyFlowAlgorithm& out);
