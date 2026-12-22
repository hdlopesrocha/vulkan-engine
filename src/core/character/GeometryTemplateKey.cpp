#include "src/core/character/GeometryTemplateKey.hpp"

#include <iomanip>
#include <sstream>

std::string GeometryTemplateKey::canonicalString() const {
    std::ostringstream out;
    out << nameSpace << "/" << name << "@" << schemaVersion << "#"
        << std::hex << std::setfill('0') << std::setw(16) << contentHash;
    return out.str();
}

bool GeometryTemplateKey::operator==(const GeometryTemplateKey& other) const {
    return nameSpace == other.nameSpace && name == other.name &&
           schemaVersion == other.schemaVersion &&
           contentHash == other.contentHash;
}

bool GeometryTemplateKey::operator<(const GeometryTemplateKey& other) const {
    if (nameSpace != other.nameSpace) return nameSpace < other.nameSpace;
    if (name != other.name) return name < other.name;
    if (schemaVersion != other.schemaVersion)
        return schemaVersion < other.schemaVersion;
    return contentHash < other.contentHash;
}
