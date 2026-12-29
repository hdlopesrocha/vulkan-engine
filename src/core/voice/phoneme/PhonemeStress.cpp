#include "src/core/voice/phoneme/PhonemeStress.hpp"

const char* phonemeStressKey(PhonemeStress stress) {
    switch (stress) {
        case PhonemeStress::Primary: return "primary";
        case PhonemeStress::Secondary: return "secondary";
        case PhonemeStress::None: return "none";
    }
    return "none";
}

bool phonemeStressFromDigit(int digit, PhonemeStress& out) {
    switch (digit) {
        case 0: out = PhonemeStress::None; return true;
        case 1: out = PhonemeStress::Primary; return true;
        case 2: out = PhonemeStress::Secondary; return true;
        default: return false;
    }
}

int phonemeStressToDigit(PhonemeStress stress) {
    switch (stress) {
        case PhonemeStress::Primary: return 1;
        case PhonemeStress::Secondary: return 2;
        case PhonemeStress::None: return 0;
    }
    return 0;
}
