# `src/world/architecture/` API

## `ArchitectureModel` (`ArchitectureModel.hpp`)

Scene-agnostic connectivity/accessibility/site document model.

### Nested data types
- `DesignTargets`: `minCorridorWidth=1.2`, `minAccessibleCorridorWidth=1.8`, `minDoorClearWidth=0.9`, `minAccessibleDoorClearWidth=1.0`, `minRampLandingLength=1.5`, `maxRampSlope=0.05`, `minStairClearWidth=1.0`, `minStairRise=0.10`, `maxStairRise=0.22`, `minStairRun=0.22`, `maxStairRun=0.40`, `minHandrailHeight=0.9`, `maxHandrailHeight=1.05`, `minGuardrailHeight=1.1`, `accessibleWcTurningDiameter=1.5`, `sampleClearance=0.02`.
- `Space`: `id, type, zone, access, boundsMin, boundsMax, floorY, height, accessible, required, exteriorSafe, probePoints`.
- `Portal`: `id, type, spaceA, spaceB, center, normal, width, clearWidth, height, floorY, accessible`.
- `Corridor`: `id, spaceA, spaceB, points, width, clearWidth, accessible`.
- `Stair`: `id, lowerSpace, upperSpace, lower, upper, path, width, rise, run, handrailHeight, steps, handrails, handrailContinuous, profile` (`"standard"` or `"existing-terrace"`).
- `Ramp`: `id, lowerSpace, upperSpace, lower, upper, width, clearWidth, landingLower, landingUpper, accessible`.
- `LiftLanding`: `space, level, doorCenter, doorNormal, landingPoint, insidePoint, clearWidth, accessible`.
- `Lift`: `id, shaftMin, shaftMax, cabinMin, cabinMax, landings`.
- `Sign`: `id, text, space, targetSpace, position, normal, width, height, accessible, emergency`.
- `Route`: `id, category, from, to, accessible, required`.
- `Road`: `id, points, width, clearHeight`.
- `ParkingSection`: `id, space, accessible, baySamples, aisleSamples`.
- `PedestrianPath`: `id, spaceA, spaceB, points, width, accessible`.
- `LightingFixture` / `LightingZone`: fixture `{position, type, solidGeometry}`; zone `{id, space, required, nightReadable, fixtures}`.
- `Site`: `forestMin, forestMax, rootMin, rootLength, roads, parkingSections, pedestrianPaths`.

### Methods
- `bool loadFromFile(const std::string& path, std::string* error = nullptr)`
- `bool fromJson(const geojson::Value& root, std::string* error = nullptr)` — parses format `architecture-connectivity`, version 1, then runs `validate()`.
- `bool validate(std::string* error = nullptr) const` — validates IDs, references, bounds, targets, lift/landing and site structure.
- Accessors: `format()`, `version()`, `targets()`, `spaces()`, `portals()`, `corridors()`, `stairs()`, `ramps()`, `lifts()`, `signs()`, `routes()`, `site()`, `lightingZones()`.

## `ArchitectureValidator` (`ArchitectureValidator.hpp`)

- `using Probe = std::function<float(const glm::vec3&)>` — signed distance of the loaded scene; negative inside solid, positive in free space.
- `struct Issue { std::string id; std::string type; std::string attempted; std::string reason; }`
- `struct Report { std::vector<Issue> issues; int checks; int validatedEdges; int validatedRoutes; int signCount; int lightingZones; int legacyStairExceptions; bool passed() const; }`
- `Report validate(const ArchitectureModel& model, const Probe& probe) const` — probes space interiors, portals, corridors, stairs (including clearance and handrails/legacy profile accounting), ramps, lifts and landing doors, routes, signs, roads, parking emptiness/accessibility, lighting fixtures and root bounds; only geometry-validated edges enter the full/accessible journey graphs.
