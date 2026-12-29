#include "src/world/worldgen/WorldGenerationDependencyGraph.hpp"

#include <algorithm>
#include <queue>
#include <sstream>

namespace {

bool stageValid(WorldGenerationStage stage) {
    const int value = static_cast<int>(stage);
    return value >= 0 && value < static_cast<int>(kWorldGenerationStageCount);
}

} // namespace

WorldGenerationDependencyGraph::WorldGenerationDependencyGraph() {
    resetCanonical();
}

WorldGenerationDependencyGraph WorldGenerationDependencyGraph::canonical() {
    return WorldGenerationDependencyGraph();
}

void WorldGenerationDependencyGraph::clear() { prerequisites_.fill(0u); }

void WorldGenerationDependencyGraph::resetCanonical() {
    clear();
    for (int i = 1; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        const auto stage = static_cast<WorldGenerationStage>(i);
        const auto prerequisite = static_cast<WorldGenerationStage>(i - 1);
        prerequisites_[static_cast<std::size_t>(stage)] =
            worldGenerationStageBit(prerequisite);
    }
}

WorldGenerationStageMask WorldGenerationDependencyGraph::validStageMask() {
    return kAllWorldGenerationStagesMask;
}

bool WorldGenerationDependencyGraph::addDependency(
    WorldGenerationStage stage, WorldGenerationStage prerequisite) {
    if (!stageValid(stage) || !stageValid(prerequisite)) return false;
    prerequisites_[static_cast<std::size_t>(stage)] |=
        worldGenerationStageBit(prerequisite);
    return true;
}

bool WorldGenerationDependencyGraph::removeDependency(
    WorldGenerationStage stage, WorldGenerationStage prerequisite) {
    if (!stageValid(stage) || !stageValid(prerequisite)) return false;
    prerequisites_[static_cast<std::size_t>(stage)] &=
        static_cast<WorldGenerationStageMask>(
            ~worldGenerationStageBit(prerequisite));
    return true;
}

WorldGenerationStageMask WorldGenerationDependencyGraph::prerequisitesOf(
    WorldGenerationStage stage) const {
    if (!stageValid(stage)) return 0u;
    return prerequisites_[static_cast<std::size_t>(stage)];
}

WorldGenerationStageMask WorldGenerationDependencyGraph::dependentsOf(
    WorldGenerationStage stage) const {
    if (!stageValid(stage)) return 0u;
    const WorldGenerationStageMask bit = worldGenerationStageBit(stage);
    WorldGenerationStageMask result = 0u;
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        if ((prerequisites_[static_cast<std::size_t>(i)] & bit) != 0u)
            result |= static_cast<WorldGenerationStageMask>(1u << i);
    }
    return result;
}

WorldGenerationStageMask WorldGenerationDependencyGraph::withPrerequisites(
    WorldGenerationStageMask mask) const {
    mask &= validStageMask();
    bool changed = true;
    while (changed) {
        changed = false;
        WorldGenerationStageMask next = mask;
        for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
            if ((mask & (1u << i)) != 0u)
                next |= prerequisites_[static_cast<std::size_t>(i)];
        }
        next &= validStageMask();
        if (next != mask) {
            mask = next;
            changed = true;
        }
    }
    return mask;
}

bool WorldGenerationDependencyGraph::topologicalOrder(
    WorldGenerationStageMask enabledStages,
    std::vector<WorldGenerationStage>& order) const {
    order.clear();
    const WorldGenerationStageMask mask = enabledStages & validStageMask();
    std::array<int, kWorldGenerationStageCount> indegree{};
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        if ((mask & (1u << i)) == 0u) continue;
        WorldGenerationStageMask deps = prerequisites_[static_cast<std::size_t>(i)];
        int count = 0;
        for (int j = 0; j < static_cast<int>(kWorldGenerationStageCount); ++j) {
            if ((deps & (1u << j)) != 0u &&
                (mask & (1u << j)) != 0u) {
                ++count;
            }
        }
        indegree[static_cast<std::size_t>(i)] = count;
    }
    std::priority_queue<int, std::vector<int>, std::greater<int>> ready;
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        if ((mask & (1u << i)) != 0u && indegree[static_cast<std::size_t>(i)] == 0)
            ready.push(i);
    }
    while (!ready.empty()) {
        const int current = ready.top();
        ready.pop();
        order.push_back(static_cast<WorldGenerationStage>(current));
        const WorldGenerationStageMask dependents = dependentsOf(
            static_cast<WorldGenerationStage>(current));
        for (int j = 0; j < static_cast<int>(kWorldGenerationStageCount); ++j) {
            if ((dependents & (1u << j)) == 0u ||
                (mask & (1u << j)) == 0u) {
                continue;
            }
            auto& deg = indegree[static_cast<std::size_t>(j)];
            --deg;
            if (deg == 0) ready.push(j);
        }
    }
    return order.size() ==
           static_cast<std::size_t>(__builtin_popcount(static_cast<unsigned>(mask)));
}

bool WorldGenerationDependencyGraph::validate(
    WorldGenerationStageMask enabledStages, std::string* error,
    std::vector<WorldGenerationStage>* cycle) const {
    if (error != nullptr) error->clear();
    if (cycle != nullptr) cycle->clear();
    const WorldGenerationStageMask mask = enabledStages & validStageMask();
    if ((enabledStages & static_cast<WorldGenerationStageMask>(
                               ~validStageMask())) != 0u) {
        if (error != nullptr) *error = "enabled stage mask has unknown bits";
        return false;
    }
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        if ((mask & (1u << i)) == 0u) continue;
        const WorldGenerationStageMask deps =
            prerequisites_[static_cast<std::size_t>(i)];
        if ((deps & (1u << i)) != 0u) {
            if (cycle != nullptr)
                cycle->push_back(static_cast<WorldGenerationStage>(i));
            if (error != nullptr) {
                *error = std::string("stage '") +
                         worldGenerationStageName(
                             static_cast<WorldGenerationStage>(i)) +
                         "' depends on itself";
            }
            return false;
        }
        const WorldGenerationStageMask missing = deps & ~mask;
        if (missing != 0u) {
            for (int j = 0; j < static_cast<int>(kWorldGenerationStageCount);
                 ++j) {
                if ((missing & (1u << j)) != 0u) {
                    if (error != nullptr) {
                        *error = std::string("stage '") +
                                 worldGenerationStageName(
                                     static_cast<WorldGenerationStage>(i)) +
                                 "' requires disabled prerequisite '" +
                                 worldGenerationStageName(
                                     static_cast<WorldGenerationStage>(j)) +
                                 "'";
                    }
                    return false;
                }
            }
        }
        if ((deps & static_cast<WorldGenerationStageMask>(
                        ~validStageMask())) != 0u) {
            if (error != nullptr)
                *error = "stage has an unknown prerequisite";
            return false;
        }
    }
    std::vector<WorldGenerationStage> order;
    if (topologicalOrder(mask, order)) return true;
    // Find a deterministic cycle path for diagnostics.
    std::array<int, kWorldGenerationStageCount> state{}; // 0 new, 1 visiting, 2 done
    std::vector<int> stack;
    std::vector<int> path;
    const auto dfs = [&](auto&& self, int node) -> bool {
        state[static_cast<std::size_t>(node)] = 1;
        stack.push_back(node);
        const WorldGenerationStageMask deps =
            prerequisites_[static_cast<std::size_t>(node)] & mask;
        for (int next = 0; next < static_cast<int>(kWorldGenerationStageCount);
             ++next) {
            if ((deps & (1u << next)) == 0u) continue;
            if (state[static_cast<std::size_t>(next)] == 1) {
                const auto it = std::find(stack.begin(), stack.end(), next);
                if (it != stack.end())
                    path.assign(it, stack.end());
                path.push_back(next);
                return true;
            }
            if (state[static_cast<std::size_t>(next)] == 0 &&
                self(self, next))
                return true;
        }
        stack.pop_back();
        state[static_cast<std::size_t>(node)] = 2;
        return false;
    };
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        if ((mask & (1u << i)) != 0u &&
            state[static_cast<std::size_t>(i)] == 0 && dfs(dfs, i)) {
            break;
        }
    }
    if (cycle != nullptr) {
        for (int node : path)
            cycle->push_back(static_cast<WorldGenerationStage>(node));
    }
    if (error != nullptr) {
        std::ostringstream out;
        out << "dependency cycle";
        if (!path.empty()) {
            out << ": ";
            for (std::size_t i = 0; i < path.size(); ++i) {
                if (i > 0) out << " -> ";
                out << worldGenerationStageName(
                    static_cast<WorldGenerationStage>(path[i]));
            }
        }
        *error = out.str();
    }
    return false;
}

WorldGenerationStageMask WorldGenerationDependencyGraph::invalidatedStages(
    WorldGenerationStageMask changedStages,
    WorldGenerationStageMask enabledStages) const {
    const WorldGenerationStageMask enabled = enabledStages & validStageMask();
    WorldGenerationStageMask result = changedStages & enabled;
    bool changed = true;
    while (changed) {
        changed = false;
        WorldGenerationStageMask next = result;
        for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
            if ((result & (1u << i)) == 0u) continue;
            next |= dependentsOf(static_cast<WorldGenerationStage>(i)) &
                    enabled;
        }
        if (next != result) {
            result = next;
            changed = true;
        }
    }
    return result;
}
