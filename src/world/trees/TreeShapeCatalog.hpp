#pragma once

#include "src/core/types/TestShape.hpp"
#include "src/world/trees/TreePresets.hpp"

// Mapping between the TestShape dropdown entries and the paper's tree
// archetypes. Kept out of either header so TestShape stays renderer-agnostic
// and tree/ does not depend on the UI catalogue.

inline bool isTreeShape(TestShape shape) {
    switch (shape) {
        case TestShape::GeneratedTree:
        case TestShape::TreePaper3a:
        case TestShape::TreePaper3b:
        case TestShape::TreePaper3c:
        case TestShape::TreePaper3d:
        case TestShape::ShrubPaper4a:
        case TestShape::ShrubPaper4b:
        case TestShape::TreePaper5a:
        case TestShape::TreePaper5b:
        case TestShape::TreePaper6a:
        case TestShape::TreePaper6b:
        case TestShape::ShrubPaper7:
        case TestShape::TreePaper8:
        case TestShape::TreePaper9:
        case TestShape::TreePaper12:
        case TestShape::TreeCorkYoung:
        case TestShape::TreeCorkMiddleAged:
        case TestShape::TreeCorkOld:
            return true;
        default:
            return false;
    }
}

inline tree::TreePreset treePresetForShape(TestShape shape) {
    switch (shape) {
        case TestShape::GeneratedTree: return tree::TreePreset::Generic;
        case TestShape::TreePaper3a:   return tree::TreePreset::Paper3a;
        case TestShape::TreePaper3b:   return tree::TreePreset::Paper3b;
        case TestShape::TreePaper3c:   return tree::TreePreset::Paper3c;
        case TestShape::TreePaper3d:   return tree::TreePreset::Paper3d;
        case TestShape::ShrubPaper4a:  return tree::TreePreset::Paper4a;
        case TestShape::ShrubPaper4b:  return tree::TreePreset::Paper4b;
        case TestShape::TreePaper5a:   return tree::TreePreset::Paper5a;
        case TestShape::TreePaper5b:   return tree::TreePreset::Paper5b;
        case TestShape::TreePaper6a:   return tree::TreePreset::Paper6a;
        case TestShape::TreePaper6b:   return tree::TreePreset::Paper6b;
        case TestShape::ShrubPaper7:   return tree::TreePreset::Paper7;
        case TestShape::TreePaper8:    return tree::TreePreset::Paper8;
        case TestShape::TreePaper9:    return tree::TreePreset::Paper9;
        case TestShape::TreePaper12:        return tree::TreePreset::Paper12;
        case TestShape::TreeCorkYoung:      return tree::TreePreset::CorkYoung;
        case TestShape::TreeCorkMiddleAged: return tree::TreePreset::CorkMiddleAged;
        case TestShape::TreeCorkOld:        return tree::TreePreset::CorkOld;
        default:                            return tree::TreePreset::Count;
    }
}

inline TestShape testShapeForTreePreset(tree::TreePreset preset) {
    switch (preset) {
        case tree::TreePreset::Generic: return TestShape::GeneratedTree;
        case tree::TreePreset::Paper3a: return TestShape::TreePaper3a;
        case tree::TreePreset::Paper3b: return TestShape::TreePaper3b;
        case tree::TreePreset::Paper3c: return TestShape::TreePaper3c;
        case tree::TreePreset::Paper3d: return TestShape::TreePaper3d;
        case tree::TreePreset::Paper4a: return TestShape::ShrubPaper4a;
        case tree::TreePreset::Paper4b: return TestShape::ShrubPaper4b;
        case tree::TreePreset::Paper5a: return TestShape::TreePaper5a;
        case tree::TreePreset::Paper5b: return TestShape::TreePaper5b;
        case tree::TreePreset::Paper6a: return TestShape::TreePaper6a;
        case tree::TreePreset::Paper6b: return TestShape::TreePaper6b;
        case tree::TreePreset::Paper7:  return TestShape::ShrubPaper7;
        case tree::TreePreset::Paper8:  return TestShape::TreePaper8;
        case tree::TreePreset::Paper9:  return TestShape::TreePaper9;
        case tree::TreePreset::Paper12:        return TestShape::TreePaper12;
        case tree::TreePreset::CorkYoung:      return TestShape::TreeCorkYoung;
        case tree::TreePreset::CorkMiddleAged: return TestShape::TreeCorkMiddleAged;
        case tree::TreePreset::CorkOld:        return TestShape::TreeCorkOld;
        default:                               return TestShape::GeneratedTree;
    }
}
