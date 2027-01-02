#pragma once

#include <functional>
#include <string>
#include <vector>

#include "src/world/civilizations/BuildingGenerationResult.hpp"
#include "src/world/civilizations/BuildingProgramDescriptor.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// One registered building programme: stable descriptor plus a generate
// callback over the existing generator implementations. Programmes are value
// objects owned by BuildingTypologyRegistry; there is no global mutable state.
class BuildingProgram {
public:
    using GenerateFunction = std::function<BuildingGenerationResult(
        const HistoricalDatabase&, const BuildingRequest&)>;

    BuildingProgram() = default;
    BuildingProgram(BuildingProgramDescriptor descriptor,
                    GenerateFunction generateFunction);

    const BuildingProgramDescriptor& descriptor() const { return descriptor_; }
    const std::string& id() const { return descriptor_.programId; }
    const std::string& generatorId() const { return descriptor_.generatorId; }
    bool valid() const;
    BuildingGenerationResult generate(const HistoricalDatabase& db,
                                      const BuildingRequest& request) const;

    // Built-in adapters wrapping existing generators (residential, religious,
    // agricultural landscape). Future families register their own program via
    // BuildingTypologyRegistry::registerProgram().
    static std::vector<BuildingProgram> builtinPrograms();

private:
    BuildingProgramDescriptor descriptor_;
    GenerateFunction generate_;
};
