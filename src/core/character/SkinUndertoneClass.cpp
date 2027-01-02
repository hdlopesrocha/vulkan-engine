#include "src/core/character/SkinUndertoneClass.hpp"

const char* skinUndertoneClassName(SkinUndertoneClass value) {
    switch (value) {
        case SkinUndertoneClass::Neutral: return "Neutral";
        case SkinUndertoneClass::Warm: return "Warm";
        case SkinUndertoneClass::Cool: return "Cool";
        case SkinUndertoneClass::Olive: return "Olive";
        default: return "Neutral";
    }
}
