# Expression core

Small, deterministic, Vulkan-free expression language used by scene-program
`.vkscene` documents. One type per header:

| File | Role |
|------|------|
| `ExpressionLimits.hpp` | Parse/eval/call/array resource bounds (header-only POD). |
| `ExpressionValue.hpp/.cpp` | Tagged value: null, bool, double number, string, `glm::vec2/3/4`, ordered array, ordered record. |
| `Expression.hpp/.cpp` | Recursive-descent parser/compiler into an immutable shared AST. |
| `ExpressionEvaluator.hpp/.cpp` | Lexical scopes, compile cache keyed by source string, bounded evaluator, built-in math/vector/record/hash/noise/quaternion functions, optional host callback for user functions/actions. |
| `detail/ExpressionAst.hpp` | Internal AST node definitions shared by compiler/evaluator only. |

## Expression syntax

- Literals: numbers (decimal, exponent, `0x` hex), single/double-quoted strings
  with escapes, `true`, `false`, `null`, arrays `[a, b]`, records
  `{key: expr}` / `record("key", value, ...)`.
- Operators (lowest to highest precedence): ternary `?:`, `||`, `&&`,
  `== !=`, `< <= > >=`, `+ -`, `* / %`, unary `! - +`, postfix
  calls/index `.field`/swizzle. `&&`/`||` and `?:` short-circuit.
- `+` handles numbers, strings, arrays (concatenation) and numeric vectors;
  other arithmetic accepts numbers and vectors (scalar broadcast or matching
  vector dimension). `%` is `fmod`; `mod(x, y)` is floor-mod.
- Swizzles `.x .y .z .w` (1..4 components, duplicates allowed) work on vectors;
  field access on records and numeric indexing on arrays/vectors/strings are
  supported.
- Built-in constants: `pi`, `halfPi`, `tau`.
- Built-in functions: `vec2/3/4`, `record`, `array`, `len`, `keys`, `values`,
  `has`, `get`, `call`, `dot`, `cross`, `length`, `normalize`, `min`, `max`,
  `abs`, `sign`, `floor`, `ceil`, `round`, `fract`, `sqrt`, `pow`, `exp`,
  `log`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `hypot`,
  `clamp`, `mix`, `lerp`, `smoothstep`, `step`, `mod`, `radians`, `degrees`,
  `hash32`, `hash01`, `hash`, `noise3`, `yawQuat`, `eulerQuat`, `quatMul`,
  `quatRotate`, `quatNormalize`, `rotateYaw`.
- Quaternions are `vec4(x, y, z, w)`; `eulerQuat` matches
  `Transformation::getRotation` (`qy * qx * qz`, degrees).
- `hash32(x)` / `hash01(x)` reproduce the historical Football Stadium
  `hashU32` / `hash01` helpers bit-for-bit (`hash01` divides the low 24 bits by
  `16777216.0f`); inputs are truncated and reduced modulo 2^32. The stadium
  program now calls these built-ins directly, and `scripts/test_scene_program.sh`
  pins parity with a reference implementation.
  `hash(seed, i)` hashes `hashU32(hashU32(seed) ^ hashU32(i * 0x9E3779B1))`.
  `noise3` wraps `WindFieldCpu::perlinNoise3D`.

## Limits and errors

`Expression::compile` enforces `maxParseDepth`/`maxParseNodes`;
`ExpressionEvaluator` enforces `maxEvalDepth`, shared `maxEvalSteps`
(reset with `resetBudget()`), `maxCallDepth` and `maxArrayLength`. Every
arithmetic/builtin result is checked finite; division/modulo by zero, domain
errors and unknown variables/functions/fields return clear error strings.
There is no mutable global state; evaluator state (scopes, compile cache,
budgets) is per instance. `ExpressionValue::isFinite()` also checks nested
arrays/records.
