#include "src/geometry/character/CharacterHairGpuHeader.hpp"

bool CharacterHairGpuHeader::valid() const {
    const bool layout =
        version == 1u && headerWords == 8u && strandWords == 6u &&
        nodeWords == 4u && totalWords >= headerWords &&
        strandOffset == headerWords &&
        nodeOffset == strandOffset + strandCount * strandWords &&
        totalWords == nodeOffset + nodeCount * nodeWords;
    if (!layout) return false;
    if (strandCount == 0u) return nodeCount == 0u;
    return rootNode < nodeCount && nodeCount <= 2u * strandCount;
}
