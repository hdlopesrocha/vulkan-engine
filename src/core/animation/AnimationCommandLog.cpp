#include "src/core/animation/AnimationCommandLog.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

#include "src/core/animation/AnimationCommandRegistry.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
uint64_t mixStr(uint64_t h, const std::string& s) {
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    h ^= 0xffu; h *= 1099511628211ull;
    return h;
}
} // namespace

AnimationCommand* AnimationCommandLog::find(const std::string& id) {
    for (AnimationCommand& c : commands) if (c.id == id) return &c;
    return nullptr;
}

const AnimationCommand* AnimationCommandLog::find(const std::string& id) const {
    for (const AnimationCommand& c : commands) if (c.id == id) return &c;
    return nullptr;
}

int AnimationCommandLog::indexOf(const std::string& id) const {
    for (size_t i = 0; i < commands.size(); ++i)
        if (commands[i].id == id) return static_cast<int>(i);
    return -1;
}

bool AnimationCommandLog::contains(const std::string& id) const {
    return indexOf(id) >= 0;
}

std::string AnimationCommandLog::allocateId(const std::string& prefix) {
    const std::string p = prefix.empty() ? "cmd_" : prefix;
    uint64_t n = commands.size() + 1;
    for (;;) {
        std::ostringstream ss;
        ss << p << std::setw(6) << std::setfill('0') << n++;
        if (!contains(ss.str())) return ss.str();
    }
}

uint64_t AnimationCommandLog::allocateSequence() {
    if (nextSequence == 0) nextSequence = 1;
    return nextSequence++;
}

void AnimationCommandLog::sort() {
    std::stable_sort(commands.begin(), commands.end(),
                     [](const AnimationCommand& a, const AnimationCommand& b) {
                         if (a.timeSeconds != b.timeSeconds) return a.timeSeconds < b.timeSeconds;
                         if (a.sequence != b.sequence) return a.sequence < b.sequence;
                         return a.id < b.id;
                     });
}

void AnimationCommandLog::normalizeSequences() {
    uint64_t maxSeq = nextSequence == 0 ? 1 : nextSequence;
    for (AnimationCommand& c : commands) maxSeq = std::max(maxSeq, c.sequence + 1);
    nextSequence = maxSeq;
    std::set<uint64_t> used;
    for (AnimationCommand& c : commands) {
        if (c.sequence == 0 || used.count(c.sequence)) c.sequence = allocateSequence();
        used.insert(c.sequence);
    }
    sort();
}

bool AnimationCommandLog::add(AnimationCommand command, std::string* error,
                              bool assignMissingIdentity) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (assignMissingIdentity) {
        if (command.id.empty()) command.id = allocateId();
        if (command.sequence == 0) command.sequence = allocateSequence();
    } else if (command.id.empty()) {
        return fail("command id is empty");
    }
    if (contains(command.id)) return fail("duplicate command id: " + command.id);
    std::string basicError;
    if (!command.validBasic(&basicError)) return fail(basicError);
    command.sortDependencies();
    if (std::find(command.dependencies.begin(), command.dependencies.end(), command.id) !=
        command.dependencies.end())
        return fail("command depends on itself: " + command.id);
    if (command.sequence >= nextSequence) nextSequence = command.sequence + 1;
    commands.push_back(std::move(command));
    sort();
    return true;
}

bool AnimationCommandLog::remove(const std::string& id) {
    const int idx = indexOf(id);
    return idx >= 0 && removeAt(idx);
}

bool AnimationCommandLog::removeAt(int index) {
    if (index < 0 || index >= static_cast<int>(commands.size())) return false;
    commands.erase(commands.begin() + index);
    return true;
}

bool AnimationCommandLog::duplicate(const std::string& id, std::string* newId,
                                    std::string* error) {
    const AnimationCommand* source = find(id);
    if (!source) {
        if (error) *error = "command not found: " + id;
        return false;
    }
    AnimationCommand copy = *source;
    // Strip dependencies on commands that may have been deleted and avoid
    // duplicating id-identity dependency edges.
    copy.id = allocateId();
    copy.sequence = 0;
    const std::string createdId = copy.id;
    copy.description = source->description.empty()
        ? ("Copy of " + id) : (source->description + " (copy)");
    copy.status = AnimationCommandStatus::Pending;
    copy.error.clear();
    copy.validationInfo.clear();
    copy.recorded = true;
    const bool ok = add(std::move(copy), error);
    if (ok && newId) *newId = createdId;
    return ok;
}

bool AnimationCommandLog::moveToIndex(const std::string& id, int newIndex) {
    const int oldIndex = indexOf(id);
    if (oldIndex < 0) return false;
    sort();
    const int sortedOld = indexOf(id);
    const AnimationCommand& target = commands[static_cast<size_t>(sortedOld)];
    int first = sortedOld;
    while (first > 0 && commands[static_cast<size_t>(first - 1)].timeSeconds == target.timeSeconds)
        --first;
    int last = sortedOld;
    while (last + 1 < static_cast<int>(commands.size()) &&
           commands[static_cast<size_t>(last + 1)].timeSeconds == target.timeSeconds)
        ++last;
    const int clamped = std::clamp(newIndex, first, last);
    if (clamped == sortedOld) return true;
    AnimationCommand moving = commands[static_cast<size_t>(sortedOld)];
    commands.erase(commands.begin() + sortedOld);
    commands.insert(commands.begin() + clamped, std::move(moving));
    // Reassign canonical global sequences preserving the new chronological
    // order. This keeps strictly monotone (time, sequence, id) ordering.
    for (int i = 0; i < static_cast<int>(commands.size()); ++i)
        commands[static_cast<size_t>(i)].sequence = static_cast<uint64_t>(i + 1);
    nextSequence = std::max<uint64_t>(nextSequence, commands.size() + 1);
    sort();
    return true;
}

bool AnimationCommandLog::setEnabled(const std::string& id, bool enabled) {
    if (AnimationCommand* c = find(id)) {
        c->enabled = enabled;
        return true;
    }
    return false;
}

bool AnimationCommandLog::setStatus(const std::string& id, AnimationCommandStatus status,
                                    const std::string& error,
                                    const std::string& validation) {
    AnimationCommand* c = find(id);
    if (!c) return false;
    c->status = status;
    if (!error.empty()) c->error = error;
    if (!validation.empty()) c->validationInfo = validation;
    return true;
}

bool AnimationCommandLog::edit(const std::string& id, AnimationCommand updated,
                               std::string* error) {
    AnimationCommand* existing = find(id);
    if (!existing) {
        if (error) *error = "command not found: " + id;
        return false;
    }
    if (updated.id != id) {
        if (updated.id.empty()) updated.id = id;
        else if (contains(updated.id)) {
            if (error) *error = "duplicate command id: " + updated.id;
            return false;
        }
    }
    if (updated.sequence == 0) updated.sequence = existing->sequence;
    updated.sortDependencies();
    if (std::find(updated.dependencies.begin(), updated.dependencies.end(), updated.id) !=
        updated.dependencies.end()) {
        if (error) *error = "command depends on itself: " + updated.id;
        return false;
    }
    std::string basic;
    if (!updated.validBasic(&basic)) {
        if (error) *error = basic;
        return false;
    }
    *existing = std::move(updated);
    if (existing->sequence >= nextSequence) nextSequence = existing->sequence + 1;
    sort();
    return true;
}

std::vector<std::string> AnimationCommandLog::groupOf(const std::string& group) const {
    std::vector<std::string> out;
    for (const AnimationCommand& c : commands)
        if (c.group == group) out.push_back(c.id);
    return out;
}

std::vector<std::string> AnimationCommandLog::idsInOrder() const {
    std::vector<AnimationCommand> tmp = commands;
    std::stable_sort(tmp.begin(), tmp.end(),
                     [](const AnimationCommand& a, const AnimationCommand& b) {
                         if (a.timeSeconds != b.timeSeconds) return a.timeSeconds < b.timeSeconds;
                         if (a.sequence != b.sequence) return a.sequence < b.sequence;
                         return a.id < b.id;
                     });
    std::vector<std::string> out;
    out.reserve(tmp.size());
    for (const AnimationCommand& c : tmp) out.push_back(c.id);
    return out;
}

bool AnimationCommandLog::executionOrder(std::vector<const AnimationCommand*>& out,
                                         std::string* error,
                                         bool enabledOnly) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    std::map<std::string, const AnimationCommand*> byId;
    for (const AnimationCommand& c : commands) {
        if (c.id.empty()) return fail("command log contains empty id");
        if (byId.count(c.id)) return fail("duplicate command id: " + c.id);
        byId.emplace(c.id, &c);
    }
    for (const AnimationCommand& c : commands) {
        for (const std::string& dep : c.dependencies) {
            if (dep == c.id) return fail("command depends on itself: " + c.id);
            if (!byId.count(dep)) return fail("command '" + c.id + "' depends on missing command '" + dep + "'");
        }
    }
    std::vector<const AnimationCommand*> ordered;
    ordered.reserve(commands.size());
    for (const AnimationCommand& c : commands) {
        if (enabledOnly && !c.enabled) continue;
        ordered.push_back(&c);
    }
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const AnimationCommand* a, const AnimationCommand* b) {
                         if (a->timeSeconds != b->timeSeconds) return a->timeSeconds < b->timeSeconds;
                         if (a->sequence != b->sequence) return a->sequence < b->sequence;
                         return a->id < b->id;
                     });
    // Kahn topological sort with deterministic priority by
    // (time, sequence, id). Dependencies always constrain execution even when
    // they have a later timestamp (the later command executes after its dep).
    std::map<std::string, size_t> remaining;
    std::map<std::string, std::vector<std::string>> dependents;
    std::set<std::string> included;
    for (const AnimationCommand* c : ordered) included.insert(c->id);
    for (const AnimationCommand* c : ordered) {
        size_t count = 0;
        for (const std::string& dep : c->dependencies) {
            if (included.count(dep)) {
                ++count;
                dependents[dep].push_back(c->id);
            }
        }
        remaining[c->id] = count;
    }
    auto earlier = [&](const AnimationCommand* a, const AnimationCommand* b) {
        if (a->timeSeconds != b->timeSeconds) return a->timeSeconds < b->timeSeconds;
        if (a->sequence != b->sequence) return a->sequence < b->sequence;
        return a->id < b->id;
    };
    std::vector<const AnimationCommand*> ready;
    for (const AnimationCommand* c : ordered)
        if (remaining[c->id] == 0) ready.push_back(c);
    out.clear();
    out.reserve(ordered.size());
    while (!ready.empty()) {
        auto it = std::min_element(ready.begin(), ready.end(),
            [&](const AnimationCommand* a, const AnimationCommand* b) { return earlier(a, b); });
        const AnimationCommand* next = *it;
        ready.erase(it);
        out.push_back(next);
        for (const std::string& dependent : dependents[next->id]) {
            if (--remaining[dependent] == 0) {
                auto found = byId.find(dependent);
                if (found != byId.end()) ready.push_back(found->second);
            }
        }
    }
    if (out.size() != ordered.size())
        return fail("command dependency cycle detected");
    return true;
}

bool AnimationCommandLog::validate(const AnimationCommandRegistry& registry,
                                   double framesPerSecond, double durationSeconds,
                                   std::string* error,
                                   std::vector<std::string>* warnings) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!(framesPerSecond > 0.0) || !std::isfinite(framesPerSecond))
        return fail("invalid project frame rate for command validation");
    std::set<std::string> ids;
    std::set<uint64_t> sequences;
    for (const AnimationCommand& c : commands) {
        if (!ids.insert(c.id).second) return fail("duplicate command id: " + c.id);
        if (c.sequence == 0) return fail("command sequence must be positive: " + c.id);
        if (!sequences.insert(c.sequence).second && warnings)
            warnings->push_back("duplicate command sequence at " + std::to_string(c.sequence));
        std::string cmdError;
        if (!registry.validateCommand(c, &cmdError))
            return fail("command '" + c.id + "' (" + c.type + "): " + cmdError);
        const double frames = c.timeSeconds * framesPerSecond;
        const double nearestFrame = std::round(frames);
        if (std::fabs(static_cast<double>(c.frameIndex) - nearestFrame) > 1.000001) {
            return fail("command '" + c.id + "' frame/time mismatch: frame " +
                        std::to_string(c.frameIndex) + " at time " +
                        std::to_string(c.timeSeconds) + "s");
        }
        if (durationSeconds > 0.0 && c.timeSeconds > durationSeconds + 1.0 / framesPerSecond) {
            if (warnings) warnings->push_back("command '" + c.id + "' lies past timeline duration");
        }
    }
    for (const AnimationCommand& c : commands) {
        for (const std::string& dep : c.dependencies) {
            if (dep == c.id) return fail("command depends on itself: " + c.id);
            if (!ids.count(dep))
                return fail("command '" + c.id + "' depends on missing command '" + dep + "'");
        }
    }
    std::vector<const AnimationCommand*> order;
    if (!executionOrder(order, error, false)) return false;
    return true;
}

uint64_t AnimationCommandLog::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = mixStr(h, std::to_string(nextSequence));
    for (const AnimationCommand& c : commands) {
        const uint64_t ch = c.contentHash();
        h ^= ch + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    }
    return h;
}

void AnimationCommandLog::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("schemaVersion"); w.integer(static_cast<long long>(schemaVersion));
    w.key("nextSequence"); w.string(std::to_string(nextSequence));
    w.key("commands");
    w.beginArray();
    for (const AnimationCommand& c : commands) c.writeJson(w);
    w.endArray();
    w.endObject();
}

bool AnimationCommandLog::readJson(const geojson::Value& node,
                                   AnimationCommandLog& out,
                                   std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (node.type == geojson::Value::Type::Null) {
        out = AnimationCommandLog{};
        return true;
    }
    if (!node.isObject()) return fail("commandLog must be an object");
    AnimationCommandLog log;
    if (const auto* sv = animationJsonMember(node, "schemaVersion")) {
        if (!animationJsonIsFiniteNumber(*sv) || sv->number < 1.0)
            return fail("commandLog schemaVersion is invalid");
        const int version = static_cast<int>(std::llround(sv->number));
        if (version > 1)
            return fail("unsupported commandLog schema version " + std::to_string(version));
        log.schemaVersion = static_cast<uint32_t>(version);
    }
    if (const auto* ns = animationJsonMember(node, "nextSequence")) {
        if (ns->type == geojson::Value::Type::String) {
            try { log.nextSequence = std::stoull(ns->string); }
            catch (...) { return fail("commandLog nextSequence invalid"); }
        } else if (animationJsonIsFiniteNumber(*ns) && ns->number >= 0.0) {
            log.nextSequence = static_cast<uint64_t>(ns->number);
        } else return fail("commandLog nextSequence invalid");
    }
    if (const auto* arr = animationJsonMember(node, "commands")) {
        if (!arr->isArray()) return fail("commandLog commands must be an array");
        for (const geojson::Value& cn : arr->array) {
            AnimationCommand c;
            if (!AnimationCommand::readJson(cn, c, error)) return false;
            if (log.contains(c.id)) return fail("duplicate command id: " + c.id);
            if (c.sequence == 0) c.sequence = log.allocateSequence();
            if (c.sequence >= log.nextSequence) log.nextSequence = c.sequence + 1;
            log.commands.push_back(std::move(c));
        }
    }
    log.sort();
    for (const AnimationCommand& c : log.commands)
        log.nextSequence = std::max(log.nextSequence, c.sequence + 1);
    out = std::move(log);
    return true;
}
