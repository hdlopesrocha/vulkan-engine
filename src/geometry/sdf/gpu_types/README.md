# `src/geometry/sdf/gpu_types/`

Packed std430 GPU layout mirrors owned by the SDF/composite-brush modules.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `CompositeInstruction.hpp` | One compact GPU instruction. std430 base alignment is 4 for a struct of |
| `CompositeOpcode.hpp` | Opcodes of the flattened GPU program. The first seven values match the |
| `CompositePrimitiveGpu.hpp` | GPU mirror of the SDF-relevant part of CompositePrimitive. Field packing |
