#pragma once

#include "src/core/commands/Command.hpp"
#include "src/world/trees/TreeParameters.hpp"

class SetActiveTreeParamsCommand : public Command {
public:
    SetActiveTreeParamsCommand(tree::TreeParameters params_) : params(params_) {}
    const char* name() const override { return "SetActiveTreeParamsCommand"; }

    tree::TreeParameters params;
};
