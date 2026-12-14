# HarfBuzz headers (vendored)

Public HarfBuzz 8.3.0 headers, copied from Ubuntu's `libharfbuzz-dev` package
so the font-to-SDF text path builds on hosts that only have the runtime
`libharfbuzz.so.0` installed. The Makefile prefers `pkg-config harfbuzz` when
the system development package is present; otherwise it adds
`third_party/harfbuzz/include/harfbuzz` and links `-l:libharfbuzz.so.0`.

HarfBuzz is distributed under the MIT license; see [`LICENSE`](LICENSE). Only
the headers are vendored; the runtime library comes from the host. Do not edit
these files.
