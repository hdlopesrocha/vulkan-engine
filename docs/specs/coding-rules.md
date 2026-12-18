# Coding rules

Project-wide C++ organisation rules. They exist so a folder can be read and
changed one type at a time: the header names the type, the `.cpp` holds its
behaviour, and nothing pulls in a pile of unrelated declarations by accident.
`src/world/weather/` is the reference folder that already follows them; see
[`../../weather/README.md`](../../weather/README.md) and
[`docs/specs/weather.md`](weather.md).

## One public type per header

- Every public `struct`, `class` and `enum class` gets its own `.hpp` named
  after it (`NightSettings.hpp`, `WeatherPreset.hpp`, `AtmosphereQuality.hpp`,
  ...). Do not add a second public type to an existing header just because the
  two are related.
- A header may also hold the constants, name tables and free functions that
  belong to that one type (`kSeasonNames` with `Season`, `lerpMoon()` with
  `MoonSettings`). That is still one owner; it is not a mixed-purpose header.
- Nested types (`SkySettings::Mode`) belong to their enclosing class and keep
  their nested spelling.
- Do not create god headers such as the former `WeatherTypes.hpp` that
  re-export a folder. A tiny compatibility umbrella is acceptable only while a
  consumer cannot be updated in the same change, and it must be documented as
  temporary.
- Internal helpers with no owning type go in a `detail/` header and stay out of
  the public API. One-line primitives may be `inline`; anything with real
  behaviour gets a `.cpp`.

## Classes over namespaces

- Do not create project namespaces. Put behaviour on the owning class, as
  static members for stateless helpers (for example `ImGuiComponents::SliderFloatField`,
  `ImGuiTheme::apply`, `Perlin2D::sample`, `Widget::categoryLabel`) or extract a
  new class in its own header when a helper has a real responsibility.
- Refer to classes directly (`WidgetManager`, `CommandRouter`, `WindowGuard`)
  rather than through a namespace prefix or a `using namespace` directive.
- Keep fields private (or protected for base classes). Expose the minimum
  const accessors; do not reach into another object's internals or make fields
  public for convenience.
- No mutable globals or file-scope singletons. Pass dependencies explicitly
  through constructor parameters or owning members; per-instance state lives in
  the object that owns it.

## Matching implementation file

- Put non-trivial behaviour in the matching `.cpp`: constructors with logic,
  capture/write, blending (`lerpState`, `lerpSnow`, ...), profile tables,
  serialization, parsing and algorithms.
- A header-only POD with default member initializers is fine when it truly has
  no behaviour (`CloudSettings`, `WindSettings`). Do not invent a `.cpp` just
  to satisfy the pattern.
- Keep implementation details in the `.cpp` in an anonymous namespace: profile
  structs, tuning tables, local remaps and helpers. If another type needs the
  helper, move it next to that type's owner instead of exporting a random
  utility.
- Declare a helper in the header only when callers need it. `lerpNight()` is
  next to `NightSettings`; a desaturation used by one preset stays inside
  `WeatherPreset.cpp`.

## Header discipline

- Include what you use. A source file that calls `lerpState()` includes
  `WeatherState.hpp` even if another header happens to include it today.
- Forward declare where possible (`namespace weather { class WeatherSystem; }`)
  instead of including a heavy header for a pointer or reference.
- No umbrella headers that pull unrelated types. Include the owning header
  directly: `CloudSettings.hpp`, `SkySettings.hpp`, `WeatherSystem.hpp`.
- Prefer the standard library and small, named includes over a project-wide
  "everything" header. Keep transitive includes from becoming an accidental
  API.
- A header must compile on its own. Verify with a syntax-only compile of each
  changed translation unit.

## Ownership and translation units

- Align translation-unit boundaries with ownership. One type's behaviour lives
  in that type's `.cpp`; the orchestrator (`WeatherSystem.cpp`) only coordinates
  the types it owns.
- Keep the public API minimal: expose the type, its documented free functions
  and the data callers must read. Implementation tables stay private.
- Pass dependencies explicitly. A type receives the objects it writes through
  a `Targets`-style aggregate or constructor parameters; it does not reach into
  a global or a singleton.
- No mutable globals. `inline constexpr` tables and constants are fine. A live
  editable instance is a member of its owner (`WeatherSystem::snow_`,
  `VegetationRenderer::windSettings_`) and is passed by pointer/reference.
- RAII for every resource; no raw owning pointers. Prefer `std::span`,
  `std::array`, `std::vector`, `constexpr` and `enum class`; avoid macros
  unless there is no alternative.

## Documentation

- Every folder keeps a `README.md` (file map + role) and, for code folders, an
  `API.md` (signature-level reference). Update them in the same change as the
  code.
- When a file is split, update every index and design note that mentions the
  old path. `src/world/weather/README.md` documents the one-type-per-file map as the
  worked example.
- Documentation is part of the definition of done, not a follow-up.

## Migration note

`src/world/weather/` is the first fully migrated folder. Existing folders are migrated
incrementally: when you touch a header that still defines several public types,
split the type you are changing (and any sibling that blocks a clean include)
in the same change. Do not start a bulk rename of an untouched folder, and do
not add new types to an un-split god header.

New code follows these rules immediately, regardless of the folder:

1. one public type per `.hpp`;
2. matching `.cpp` for behaviour;
3. include the owner, not an umbrella;
4. explicit dependencies, no mutable globals;
5. README/API/docs updated with the change.

## Review checklist

- Does the header name exactly one public type (plus its constants/helpers)?
- Is the behaviour in a `.cpp`, or is the header still a god file?
- Does every source include what it uses, and compile on its own?
- Are implementation details private (`.cpp` anonymous namespace)?
- Are dependencies passed in instead of read from globals?
- Are the folder README/API and any `docs/specs/` specification updated?
- Did a moved header leave a stale include path or documentation link?
