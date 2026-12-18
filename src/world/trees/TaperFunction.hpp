#pragma once

namespace tree {

// How a branch's radius decreases from root to tips. Continuous functions
// depend only on the segment depth; discrete ones snap at branch orders, and
// the pipe model derives every radius bottom-up from the child branches.
enum class TaperFunction {
    Exponential = 0,
    Linear,
    Inverse,
    Sigmoid,
    DiscretePerOrder,
    PipeModel,
    DaVinci,
    Count
};

inline const char* taperFunctionName(TaperFunction function) {
    switch (function) {
        case TaperFunction::Exponential:    return "Exponential (per depth)";
        case TaperFunction::Linear:         return "Linear (per depth)";
        case TaperFunction::Inverse:        return "Inverse power";
        case TaperFunction::Sigmoid:        return "Sigmoid";
        case TaperFunction::DiscretePerOrder:return "Discrete (branch order)";
        case TaperFunction::PipeModel:      return "Pipe model (split based)";
        case TaperFunction::DaVinci:        return "Da Vinci (exponent 2.5)";
        default:                            return "?";
    }
}

} // namespace tree
